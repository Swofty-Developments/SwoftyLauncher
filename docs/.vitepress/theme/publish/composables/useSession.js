import { computed, ref } from "vue";

export function useSession({ call }) {
  const state = ref("loading");
  const offlineError = ref("");
  const me = ref(null);

  const discordName = computed(() => me.value?.user.name ?? "");
  const emailAccount = computed(() => me.value?.account?.kind === "email");
  const baseName = computed(() => (emailAccount.value ? "account name" : "Discord name"));
  const copublish = computed(() => me.value?.publisher_invites !== undefined);

  const fetchMe = () => call("/v1/me");

  return { state, offlineError, me, discordName, emailAccount, baseName, copublish, fetchMe };
}
