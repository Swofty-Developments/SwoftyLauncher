<script setup lang="ts">
import { computed } from "vue";
import { useData } from "vitepress";
import type { DocsThemeConfig } from "../types";
import { useLinks } from "../links";

const { theme } = useData<DocsThemeConfig>();
const { to } = useLinks();
const repo = computed(() => theme.value.repo);
const year = new Date().getFullYear();
</script>

<template>
  <footer class="sw-foot">
    <nav aria-label="More">
      <a :href="to('/guide/')">Docs</a>
      <a :href="to('/guide/installation')">Installation</a>
      <a href="https://discord.swofty.net" rel="noopener">Discord</a>
      <a :href="repo" rel="noopener">Source code</a>
      <a :href="`${repo}/releases`" rel="noopener">Releases</a>
      <a :href="`${repo}/blob/main/LICENSE`" rel="noopener">Licence</a>
      <a :href="to('/dmca')">DMCA</a>
      <a :href="to('/terms')">Terms</a>
      <a :href="to('/privacy')">Privacy</a>
    </nav>
    <p>
      Released under the PolyForm Noncommercial 1.0.0 licence. The SDK and the addon template are MIT. The docs reuse CSS
      from the <a href="https://github.com/geode-sdk/docs" rel="noopener">Geode docs</a> under the MIT licence; see
      <a :href="`${repo}/blob/main/THIRD_PARTY.md`" rel="noopener">THIRD_PARTY.md</a>.
    </p>
    <p>Not affiliated with Codemasters, Electronic Arts, Team17, Ghost Town Games, Frontier Developments or Formula 1.</p>
    <p>&copy; {{ year }} Swofty</p>
  </footer>
</template>
