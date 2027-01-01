<script setup>
import { onBeforeUnmount, onMounted, watch } from "vue";
import SiteFooter from "../site/SiteFooter.vue";
import SiteHeader from "../site/SiteHeader.vue";
import Waves from "../site/Waves.vue";
import { session } from "../site/account";
import Invitations from "./Invitations.vue";
import SideBar from "./components/SideBar.vue";
import UnsavedBar from "./components/UnsavedBar.vue";
import AddonView from "./views/AddonView.vue";
import AddonsView from "./views/AddonsView.vue";
import ModPacksView from "./views/ModPacksView.vue";
import NoRoleView from "./views/NoRoleView.vue";
import OverviewView from "./views/OverviewView.vue";
import ProfileView from "./views/ProfileView.vue";
import PublishView from "./views/PublishView.vue";
import SignedOutView from "./views/SignedOutView.vue";
import { useLinks } from "../links";
import { GAMES } from "./games.js";
import { ApiError, Icon } from "./parts.js";
import { providePublish } from "./composables/context.js";
import { message, useRegistry } from "./composables/registry.js";
import { useAddonBrowsing } from "./composables/useAddonBrowsing.js";
import { useAddonStore } from "./composables/useAddonStore.js";
import { useAttention } from "./composables/useAttention.js";
import { useAuthorCard } from "./composables/useAuthorCard.js";
import { useAvailability } from "./composables/useAvailability.js";
import { useCreatorHref } from "./composables/useCreatorHref.js";
import { useDescriptions } from "./composables/useDescriptions.js";
import { useGallery } from "./composables/useGallery.js";
import { useGame } from "./composables/useGame.js";
import { useHashRoute } from "./composables/useHashRoute.js";
import { useLeaveGuard } from "./composables/useLeaveGuard.js";
import { useLeftAddon } from "./composables/useLeftAddon.js";
import { useModPacks } from "./composables/useModPacks.js";
import { useNavigationSync } from "./composables/useNavigationSync.js";
import { useProfileForm } from "./composables/useProfileForm.js";
import { useProfileTotals } from "./composables/useProfileTotals.js";
import { useSession } from "./composables/useSession.js";
import { useSubcategoryEdits } from "./composables/useSubcategoryEdits.js";
import { useUpload } from "./composables/useUpload.js";

const { asset } = useLinks();
const art = { f1_25: "/games/f1-25.png", overcooked_2: "/games/overcooked-2.png", f1_manager_24: "/games/f1-manager-2024.png" };

const { call, send } = useRegistry({ onSignedOut: () => (account.state.value = "signed-out") });
const account = useSession({ call });
const { state, offlineError, me, copublish, discordName, baseName, fetchMe } = account;
const game = useGame();
const { route } = useHashRoute();
const form = useProfileForm({ call, me, route, baseName });
const card = useAuthorCard({ me, form, discordName });
const totals = useProfileTotals({ call, me, game: game.game });
const store = useAddonStore({ call, me, game: game.game });
const descriptions = useDescriptions({ call, store });
const availability = useAvailability({ call, store });
const subcategories = useSubcategoryEdits({ call, store });
const gallery = useGallery({ call, send, me, store });
const upload = useUpload({ call, send, me, game: game.game, store });
const modPacks = useModPacks({ call, game: game.game });
const browsing = useAddonBrowsing({ game: game.game, store, route });
const attention = useAttention({ store, form });
const leftAddon = useLeftAddon({ route, me, store, totals, reloadMine });
const creatorHref = useCreatorHref();
const { followHash } = useNavigationSync({ route, game: game.game, store, browsing, session: account, leftAddon });

const loadMine = () => Promise.all([store.load(), totals.load(), modPacks.reload()]);

async function load() {
  state.value = "loading";
  try {
    me.value = await fetchMe();
  } catch (e) {
    me.value = null;
    if (e instanceof ApiError && e.status === 401) {
      state.value = "signed-out";
    } else {
      offlineError.value = message(e);
      state.value = "offline";
    }
    return;
  }
  state.value = "ready";
  if (!me.value.publisher) return;
  form.fill(me.value.profile);
  await loadMine();
}

async function reloadMine() {
  try {
    me.value = await fetchMe();
  } catch {
    return;
  }
  if (me.value.publisher) await loadMine();
}

function signedOut() {
  me.value = null;
  store.clear();
  modPacks.clear();
  form.fill(null);
  totals.clear();
  upload.clear();
  state.value = "signed-out";
}

providePublish({
  call, route, game, account, form, card, totals, store, descriptions, availability, subcategories, gallery, upload,
  modPacks, browsing, attention, leftAddon, creatorHref, reloadMine,
});

watch(game.game, () => totals.load());

useLeaveGuard({ form, upload });

onMounted(() => {
  window.addEventListener("hashchange", followHash);
  load();
});

onBeforeUnmount(() => window.removeEventListener("hashchange", followHash));

watch(
  () => [session.state, session.me],
  ([now]) => {
    if (now === "out" && me.value) signedOut();
    else if (now === "in" && state.value === "signed-out") load();
  },
);

const gameState = game.game;
const profileAway = form.away;
</script>

<template>
  <div class="sw pub-page">
    <Waves />
    <SiteHeader />
    <main class="pub-main pub">
      <nav class="pub-games" aria-label="Game">
        <button v-for="g in GAMES" :key="g.id" type="button" :aria-pressed="g.id === gameState" @click="gameState = g.id">
          <img :src="asset(art[g.id])" alt="" width="28" height="28" />{{ g.name }}
        </button>
      </nav>
      <p v-if="state === 'loading'" class="pub-quiet pub-loading">Checking whether you're signed in...</p>

      <div v-else-if="state === 'offline'" class="custom-block danger pub-block">
        <p class="pub-line"><Icon name="alert" /><span>{{ offlineError }} Check your connection and try again.</span></p>
        <button type="button" class="pub-btn" @click="load">Try again</button>
      </div>

      <SignedOutView v-else-if="state === 'signed-out'" />

      <template v-else-if="me">

        <Invitations v-if="!me.publisher && copublish" :call="call" :target="route.tab === 'invitations'" :accepted="reloadMine" />

        <NoRoleView v-if="!me.publisher" />

        <div v-else class="dash">
          <SideBar />

          <div class="dash-main">
            <OverviewView v-if="route.view === 'overview'" />
            <AddonsView v-else-if="route.view === 'addons'" />
            <AddonView v-else-if="route.view === 'addon'" />
            <ModPacksView v-else-if="route.view === 'modpacks'" />
            <PublishView v-else-if="route.view === 'publish'" />
            <ProfileView v-else-if="route.view === 'profile'" />
          </div>
        </div>

        <UnsavedBar v-if="profileAway" />
      </template>
    </main>
    <SiteFooter />
  </div>
</template>
