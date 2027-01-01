import { nextTick, onBeforeUnmount, onMounted, ref } from "vue";

const STEPS = {
  ArrowDown: (at, count) => (at + 1) % count,
  ArrowUp: (at, count) => (at - 1 + count) % count,
  Home: () => 0,
  End: (at, count) => count - 1,
};

/** A button that opens a menu. Bind `root` to the element around both and `button` to the button. */
export function useMenu() {
  const root = ref(null);
  const button = ref(null);
  const open = ref(false);

  const items = () => [...(root.value?.querySelectorAll('[role^="menuitem"]') ?? [])];

  async function show(last = false) {
    open.value = true;
    await nextTick();
    const all = items();
    const start = last ? all.at(-1) : all.find((item) => item.getAttribute("aria-checked") === "true") ?? all[0];
    start?.focus();
  }

  function close({ refocus = false } = {}) {
    open.value = false;
    if (refocus) button.value?.focus();
  }

  const toggle = () => (open.value ? close() : show());

  function buttonKey(event) {
    if (event.key !== "ArrowDown" && event.key !== "ArrowUp") return;
    event.preventDefault();
    show(event.key === "ArrowUp");
  }

  function menuKey(event) {
    if (event.key === "Escape") {
      event.stopPropagation();
      close({ refocus: true });
      return;
    }
    const step = STEPS[event.key];
    if (!step) return;
    event.preventDefault();
    const all = items();
    all[step(all.indexOf(document.activeElement), all.length)]?.focus();
  }

  const left = (event) => {
    if (open.value && !root.value?.contains(event.relatedTarget)) close();
  };
  const outside = (event) => {
    if (open.value && !root.value?.contains(event.target)) close();
  };

  onMounted(() => document.addEventListener("pointerdown", outside));
  onBeforeUnmount(() => document.removeEventListener("pointerdown", outside));

  return { root, button, open, toggle, close, buttonKey, menuKey, left };
}
