import { reactive } from "vue";
import { json, message } from "./registry.js";

export function useDescriptions({ call, store }) {
  const drafts = reactive({});
  const savedText = reactive({});
  const saving = reactive({});
  const savedNote = reactive({});

  store.onTrack((addon) => {
    const prev = savedText[addon.id];
    if (drafts[addon.id] === undefined || drafts[addon.id] === prev) drafts[addon.id] = addon.description ?? "";
    savedText[addon.id] = addon.description ?? "";
  });

  async function save(addon) {
    saving[addon.id] = true;
    store.errors[addon.id] = "";
    savedNote[addon.id] = false;
    try {
      const text = drafts[addon.id] ?? "";
      const out = await call(`/v1/addons/${encodeURIComponent(addon.id)}`, json({ description: text }, "PATCH"));
      drafts[addon.id] = out.description ?? "";
      store.upsert(out);
      savedNote[addon.id] = true;
    } catch (e) {
      store.errors[addon.id] = message(e);
    } finally {
      saving[addon.id] = false;
    }
  }

  return { drafts, savedText, saving, savedNote, save };
}
