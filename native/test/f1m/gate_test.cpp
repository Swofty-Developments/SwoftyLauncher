// Host unit test of what the F1 Manager 2024 loader checks before it loads the core (native/f1m/common): the
// portable SHA-256 it hashes the exe with and the arm.json gate.
#include "sha256.h"
#include "arm_gate.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

#include "check.hpp"

using check::expect;

static const char *STEAM = "1198feb7b1f39653fe51f04c9b0acb4d125a67d0e8ba6bda1fa353b3368ab356";

static std::string sha(const std::string &data, size_t step = 0)
{
    SwoftySha256 s;
    swofty_sha256_init(&s);
    if (!step) {
        swofty_sha256_update(&s, data.data(), data.size());
    } else {
        for (size_t i = 0; i < data.size(); i += step)
            swofty_sha256_update(&s, data.data() + i, std::min(step, data.size() - i));
    }
    char hex[65];
    swofty_sha256_hex(&s, hex);
    return hex;
}

static int gate(const std::string &text, const char *exe, SwoftyF1mArm *a)
{
    static std::string buf;
    buf = text;
    return swofty_f1m_arm_check(buf.data(), exe, a);
}

int main()
{
    expect(sha("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 of nothing");
    expect(sha("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 of abc");
    expect(sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
               "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
           "sha256 of the two-block FIPS vector");
    std::string million(1000000, 'a');
    expect(sha(million) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha256 of a million a");
    expect(sha(million, 4093) == sha(million), "sha256 over odd-sized updates matches one update");

    std::string good = std::string("{\"schema\": 1, \"exe_sha256\": \"") + STEAM +
                       "\", \"capabilities\": [\"career.live\", \"race.read\"],"
                       " \"addons\": {\"swofty.mp\": [\"career.live\", \"race.read\"], \"x\": []}}";
    SwoftyF1mArm a;
    expect(gate(good, STEAM, &a) == SWOFTY_F1M_ARM_OK, "arm.json naming this exe and two capabilities arms it");
    expect(a.count == 2 && !std::strcmp(a.capabilities[0], "career.live") && !std::strcmp(a.capabilities[1], "race.read"),
           "the capabilities are read in order");
    std::string upper = STEAM;
    for (auto &c : upper)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    expect(gate(good, upper.c_str(), &a) == SWOFTY_F1M_ARM_OK, "the SHA-256 compares in any case");
    expect(gate("\xef\xbb\xbf" + good, STEAM, &a) == SWOFTY_F1M_ARM_OK, "a UTF-8 byte order mark is skipped");
    std::string other = "0000000000000000000000000000000000000000000000000000000000000000";
    expect(gate(good, other.c_str(), &a) == SWOFTY_F1M_ARM_OTHER_EXE, "another exe is not armed");
    expect(gate(std::string("{\"schema\": 1, \"exe_sha256\": \"") + STEAM + "\", \"capabilities\": []}", STEAM, &a) ==
               SWOFTY_F1M_ARM_NO_CAPABILITIES,
           "no capability: not armed");
    expect(gate(std::string("{\"schema\": 1, \"exe_sha256\": \"") + STEAM + "\", \"capabilities\": [\"\"]}", STEAM, &a) ==
               SWOFTY_F1M_ARM_NO_CAPABILITIES,
           "an empty name is no capability");
    expect(gate(std::string("{\"schema\": 2, \"exe_sha256\": \"") + STEAM + "\", \"capabilities\": [\"game\"]}", STEAM, &a) ==
               SWOFTY_F1M_ARM_OTHER_SCHEMA,
           "schema 2: not this loader's");
    expect(gate("{\"schema\": 1, \"exe_sha256\": \"abc\", \"capabilities\": [\"game\"]}", STEAM, &a) == SWOFTY_F1M_ARM_NO_EXE,
           "a short SHA-256 names no exe");
    expect(gate("{\"schema\": 1, \"capabilities\": [\"game\"]}", STEAM, &a) == SWOFTY_F1M_ARM_NO_EXE, "no SHA-256 names no exe");
    expect(gate(std::string("{\"schema\": 1, \"exe_sha256\": \"") + STEAM + "\", \"capabilities\": [\"game\"]} x", STEAM, &a) ==
               SWOFTY_F1M_ARM_UNREADABLE,
           "text after the object is unreadable");
    expect(gate(std::string("{\"schema\": 1, \"exe_sha256\": \"") + STEAM +
                    "\", \"capabilities\": [\"game\"], \"capabilities\": [\"race.read\"]}",
                STEAM, &a) == SWOFTY_F1M_ARM_UNREADABLE,
           "a second capabilities key is unreadable");
    expect(gate(std::string("{\"schema\": 1, \"exe_sha256\": \"") + STEAM + "\", \"capabilities\": \"game\"}", STEAM, &a) ==
               SWOFTY_F1M_ARM_UNREADABLE,
           "capabilities that is not a list is unreadable");
    expect(gate("", STEAM, &a) == SWOFTY_F1M_ARM_UNREADABLE && gate("[]", STEAM, &a) == SWOFTY_F1M_ARM_UNREADABLE,
           "empty text and a list are unreadable");
    std::string many = std::string("{\"schema\": 1, \"exe_sha256\": \"") + STEAM + "\", \"capabilities\": [";
    for (int i = 0; i <= SWOFTY_F1M_ARM_MAX_CAPS; i++)
        many += (i ? ",\"c" : "\"c") + std::to_string(i) + "\"";
    many += "]}";
    expect(gate(many, STEAM, &a) == SWOFTY_F1M_ARM_UNREADABLE, "more capabilities than the loader keeps is unreadable");
    expect(gate(std::string("{\"exe_sha256\": \"") + STEAM + "\", \"capabilities\": [\"game\"]}", STEAM, &a) ==
               SWOFTY_F1M_ARM_OTHER_SCHEMA,
           "no schema is another schema");
    expect(std::strlen(swofty_f1m_arm_why(SWOFTY_F1M_ARM_OTHER_EXE)) > 0, "every code has a reason");
    return check::done("f1m gate");
}
