import { nextTick, ref } from "vue";
import { readRoute } from "./useHashRoute.js";

export function useLeftAddon({ route, me, store, totals, reloadMine }) {
  const note = ref("");
  const addonsTitle = ref(null);

  async function drop(gone, said) {
    store.remove(gone.id);
    totals.load();
    const here = route.view === "addon" && route.id === gone.id;
    if (here || route.view === "addons") note.value = said;
    if (!here) return;
    window.location.hash = "addons";
    Object.assign(route, readRoute());
    await nextTick();
    addonsTitle.value?.focus();
  }

  const left = (gone) => drop(gone, `You left ${gone.name}.`);

  async function lost(gone) {
    await reloadMine();
    if (me.value && !me.value.addons.includes(gone.id)) await drop(gone, `You're no longer a publisher of ${gone.name}.`);
  }

  return { note, addonsTitle, left, lost };
}
