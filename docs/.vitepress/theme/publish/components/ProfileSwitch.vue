<script setup>
import { computed } from "vue";
import UserAvatar from "../../site/UserAvatar.vue";
import { Icon } from "../parts.js";
import { usePublish } from "../composables/context.js";
import { useMenu } from "../composables/useMenu.js";

const { acting, switchBlocked } = usePublish();
const { id, profiles, switching } = acting;
const { root, button, open, toggle, close, buttonKey, menuKey, left } = useMenu();

const held = computed(() => switching.value || switchBlocked.value);
const current = computed(() => profiles.value.find((p) => p.id === id.value) ?? profiles.value[0]);

const kind = (p) => (p.kind === "group" ? "Publisher account" : "Your own profile");
const addons = (p) => (p.addons === 1 ? "1 addon" : `${p.addons} addons`);

function choose(next) {
  close({ refocus: true });
  if (!held.value) acting.switchTo(next);
}
</script>

<template>
  <div v-if="current" class="dash-acting">
    <span id="dash-acting-label" class="dash-side-label">Publishing as</span>
    <div ref="root" class="dash-acting-menu" @focusout="left">
      <button
        ref="button"
        type="button"
        class="dash-acting-btn"
        aria-haspopup="menu"
        :aria-expanded="open"
        aria-labelledby="dash-acting-label dash-acting-name"
        :aria-disabled="held || undefined"
        @click="held || toggle()"
        @keydown="held || buttonKey($event)"
      >
        <UserAvatar :user="current" :size="40" />
        <span class="dash-acting-who">
          <span id="dash-acting-name" class="dash-acting-name">{{ current.name }}</span>
          <span class="dash-acting-note">{{ kind(current) }}</span>
        </span>
        <Icon name="chevron" />
      </button>
      <Transition name="dash-acting">
        <div v-if="open" class="dash-acting-pop" role="menu" aria-labelledby="dash-acting-label" @keydown="menuKey">
          <div class="dash-acting-list" role="none">
            <button
              v-for="p in profiles"
              :key="p.id"
              type="button"
              class="dash-acting-item"
              role="menuitemradio"
              tabindex="-1"
              :aria-checked="p.id === id"
              @click="choose(p.id)"
            >
              <UserAvatar :user="p" :size="36" />
              <span class="dash-acting-who">
                <span class="dash-acting-name">{{ p.name }}</span>
                <span class="dash-acting-note">{{ kind(p) }} · {{ addons(p) }}</span>
              </span>
              <Icon v-if="p.id === id" name="check" />
            </button>
          </div>
          <a class="dash-acting-item dash-acting-new" href="#new-publisher" role="menuitem" tabindex="-1" @click="close()">
            <span class="dash-acting-plus"><Icon name="plus" /></span>
            <span class="dash-acting-name">Create a publisher</span>
          </a>
        </div>
      </Transition>
    </div>
  </div>
</template>
