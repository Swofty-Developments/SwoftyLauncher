<script setup lang="ts">
import { computed, nextTick, ref } from "vue";
import Faces from "./Faces.vue";

const props = withDefaults(defineProps<{ people: any[]; size?: number; href: (id: string) => string; more?: string }>(), { size: 18, more: undefined });

const open = ref(false);
const names = ref<HTMLElement>();
const named = computed(() => (props.people.length > 3 && !open.value ? props.people.slice(0, 2) : props.people));
const rest = computed(() => props.people.length - named.value.length);
const before = (i: number) => (!i ? "" : i === named.value.length - 1 && !rest.value ? " and " : ", ");

async function showAll() {
  const first = named.value.length;
  open.value = true;
  await nextTick();
  names.value?.querySelectorAll("a")[first]?.focus();
}
</script>

<template>
  <span class="sw-byline">
    <Faces :people="people" :size="size" :href="href" />
    <span ref="names" class="sw-byline-names">by <template v-for="(p, i) in named" :key="p.id">{{ before(i) }}<a :href="href(p.id)">{{ p.name }}</a></template><template v-if="rest"> and <a v-if="more" :href="more">{{ rest }} others</a><button v-else type="button" aria-label="Show all publishers" @click="showAll">{{ rest }} others</button></template></span>
  </span>
</template>
