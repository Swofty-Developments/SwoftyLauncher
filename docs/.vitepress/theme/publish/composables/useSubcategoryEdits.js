import { reactive } from "vue";
import { json, message } from "./registry.js";

export function useSubcategoryEdits({ call, store }) {
  const draft = reactive({});
  const saving = reactive({});
  const saved = reactive({});
  const errors = reactive({});
  const stored = (addon) => addon.subcategories ?? [];
  const choice = (addon) => draft[addon.id] ?? stored(addon);
  const dirty = (addon) => choice(addon).join() !== stored(addon).join();
  const applies = (addon) => Array.isArray(addon.subcategories) && ["cars", "liveries"].includes(addon.category);

  function pick(addon, ids) {
    draft[addon.id] = ids;
    saved[addon.id] = false;
    errors[addon.id] = "";
  }

  async function save(addon) {
    saving[addon.id] = true;
    errors[addon.id] = "";
    try {
      const out = await call(`/v1/addons/${encodeURIComponent(addon.id)}`, json({ subcategories: choice(addon) }, "PATCH"));
      store.upsert(out);
      delete draft[addon.id];
      saved[addon.id] = true;
    } catch (e) {
      errors[addon.id] = message(e);
    } finally {
      saving[addon.id] = false;
    }
  }

  return { saving, saved, errors, choice, dirty, applies, pick, save };
}
