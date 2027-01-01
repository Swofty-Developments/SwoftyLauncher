import { computed, reactive, ref } from "vue";
import { addonGame } from "../games.js";

function sortAddons(list) {
  list.sort((a, b) => b.updated_at.localeCompare(a.updated_at));
  return list;
}

export function useAddonStore({ call, me, game }) {
  const addons = ref([]);
  const loading = ref(false);
  const errors = reactive({});
  const trackers = [];

  const gameAddons = computed(() => addons.value.filter((a) => addonGame(a) === game.value));
  const onTrack = (fn) => trackers.push(fn);
  const track = (addon) => trackers.forEach((fn) => fn(addon));
  const current = (addon) => addons.value.find((a) => a.id === addon.id) ?? addon;

  function upsert(addon) {
    track(addon);
    const list = addons.value.filter((a) => a.id !== addon.id);
    list.push(addon);
    addons.value = sortAddons(list);
  }

  async function load() {
    const ids = me.value?.addons ?? [];
    loading.value = true;
    const found = await Promise.all(ids.map((id) => call(`/v1/addons/${encodeURIComponent(id)}`).catch(() => null)));
    const list = found.filter((a) => a !== null);
    list.forEach(track);
    addons.value = sortAddons(list);
    loading.value = false;
  }

  async function refresh(id) {
    upsert(await call(`/v1/addons/${encodeURIComponent(id)}`));
  }

  function remove(id) {
    addons.value = addons.value.filter((a) => a.id !== id);
    if (me.value) me.value.addons = me.value.addons.filter((x) => x !== id);
  }

  function clear() {
    addons.value = [];
  }

  return { addons, loading, errors, gameAddons, onTrack, current, upsert, load, refresh, remove, clear };
}
