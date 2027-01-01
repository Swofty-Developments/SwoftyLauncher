<script setup>
import { usePublish } from "../composables/context.js";

const NEW = "new";
const { acting, switchBlocked } = usePublish();
const { id, profiles, switching } = acting;

async function change(event) {
  const picked = event.target.value;
  if (picked === NEW) window.location.hash = "new-publisher";
  if (picked === NEW || !(await acting.switchTo(picked))) event.target.value = id.value;
}
</script>

<template>
  <label v-if="profiles.length" class="dash-acting">
    <span class="dash-side-label">Publishing as</span>
    <select class="pub-input" :value="id" :disabled="switching || switchBlocked" @change="change">
      <option v-for="p in profiles" :key="p.id" :value="p.id">{{ p.name }}{{ p.kind === "group" ? "" : " (you)" }}</option>
      <option :value="NEW">Create a publisher</option>
    </select>
  </label>
</template>
