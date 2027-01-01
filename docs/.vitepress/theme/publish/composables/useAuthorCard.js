import { computed, ref } from "vue";
import { hostOf, hueOf, monthYear } from "../parts.js";

export function useAuthorCard({ me, form, discordName }) {
  const avatarBroken = ref(false);

  const author = computed(() => {
    const hue = hueOf(me.value?.user.id ?? "");
    const name = form.draft.name.trim() || discordName.value;
    const joined = me.value?.profile?.joined ? new Date(me.value.profile.joined) : new Date();
    return {
      name,
      initial: (name[0] ?? "?").toUpperCase(),
      tint: { backgroundColor: `hsl(${hue} 38% 32%)`, color: `hsl(${hue} 90% 86%)` },
      avatar: avatarBroken.value ? null : (me.value?.profile?.avatar ?? me.value?.user.avatar ?? null),
      joined: monthYear.format(Number.isNaN(joined.getTime()) ? new Date() : joined),
      bio: form.draft.bio.trim(),
      links: form.filledLinks.value.map((l) => {
        const url = l.url.trim();
        const ok = url.startsWith("https://") && url.length > "https://".length;
        return { key: l.key, label: l.label.trim() || (ok ? hostOf(url) : ""), url: ok ? url : null };
      }),
    };
  });

  return { author, avatarBroken };
}
