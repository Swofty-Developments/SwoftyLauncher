import { onBeforeUnmount, onMounted } from "vue";
import { session } from "../../site/account";

export function useLeaveGuard({ form, upload }) {
  function holdPage(event) {
    if (!form.dirty.value && upload.phase.value !== "publishing") return;
    event.preventDefault();
    event.returnValue = "";
  }

  onMounted(() => {
    window.addEventListener("beforeunload", holdPage);
    session.leaving = () => !form.dirty.value || window.confirm("Sign out and lose the unsaved changes to your creator profile?");
  });

  onBeforeUnmount(() => {
    window.removeEventListener("beforeunload", holdPage);
    session.leaving = null;
  });
}
