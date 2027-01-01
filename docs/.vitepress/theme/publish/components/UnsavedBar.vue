<script setup>
import { Icon } from "../parts.js";
import { usePublish } from "../composables/context.js";

const { saving, save } = usePublish().form;
</script>

<template>
  <div class="pub-unsaved" role="status">
    <Icon name="alert" />
    <span>Your creator profile has unsaved changes.</span>
    <span class="pub-unsaved-actions">
      <a class="pub-btn pub-btn--small" href="#profile">Back to profile</a>
      <button
        type="button"
        class="pub-btn pub-btn--small pub-btn--primary"
        :disabled="saving"
        @click="save"
      >
        {{ saving ? "Saving..." : "Save" }}
      </button>
    </span>
  </div>
</template>
