import { ref } from "vue";

export function useProfileTotals({ call, me, game }) {
  const totals = ref(null);
  let ticket = 0;

  async function load() {
    if (!me.value?.publisher) return;
    const mine = ++ticket;
    let found = null;
    try {
      const out = await call(`/v1/publishers/${encodeURIComponent(me.value.user.id)}?game=${encodeURIComponent(game.value)}`);
      found = out?.totals ?? null;
    } catch {}
    if (mine === ticket) totals.value = found;
  }

  function clear() {
    totals.value = null;
  }

  return { totals, load, clear };
}
