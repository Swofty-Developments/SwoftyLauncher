<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from "vue";
import Icon from "../Icon.vue";
import Outline from "../../tt/Outline.vue";
import UserAvatar from "../../site/UserAvatar.vue";
import { askSignIn, me, session } from "../../site/account";
import { read } from "../../site/api";
import { useLinks } from "../../links";
import { points } from "../../tt/state";
import { lapTime } from "../../tt/format.js";

const SEASON = "game/f1_2025";
const { to } = useLinks();
const root = ref<HTMLElement>();
const top = ref<any[]>([]);
const total = ref(0);
const tracks = ref<any[]>([]);
const failed = ref(false);
let observer: IntersectionObserver | undefined;

const page = to("/time-trial/");
const link = (query: Record<string, string>) => `${page}?${new URLSearchParams(query)}`;

async function load() {
  try {
    const [ranking, season] = await Promise.all([read("/v1/tt/rankings?season=all&limit=7"), read(`/v1/tt/seasons/${SEASON}`)]);
    top.value = ranking.rows;
    total.value = ranking.total;
    tracks.value = season.tracks
      .filter((t: any) => t.weather !== "wet" && t.layout)
      .sort((a: any, b: any) => b.drivers - a.drivers)
      .slice(0, 8);
  } catch {
    failed.value = true;
  }
}

onMounted(() => {
  observer = new IntersectionObserver(
    ([entry]) => {
      if (!entry.isIntersecting) return;
      observer?.disconnect();
      load();
    },
    { rootMargin: "600px" },
  );
  observer.observe(root.value!);
});
onBeforeUnmount(() => observer?.disconnect());
</script>

<template>
  <section id="time-trial" ref="root" class="home-section home-tt" data-section="time-trial" aria-labelledby="home-tt-title">
    <header class="home-head">
      <h2 id="home-tt-title">Time Trial</h2>
      <p>
        Every lap you set in Time Trial goes on a board: stock tracks, seasons and custom tracks. Open any lap to replay it
        with its telemetry, or put two side by side.
      </p>
      <div class="home-actions">
        <a class="sw-btn sw-btn--go" :href="page">Open the boards</a>
        <a v-if="me" class="sw-btn" :href="link({ driver: me.user.id })">My laps</a>
        <button v-else-if="session.state === 'out'" type="button" class="sw-btn" @click="askSignIn">Sign in to see your laps</button>
      </div>
    </header>
    <p v-if="failed" class="home-quiet">The boards didn't load. <a :href="page">Open them</a> to try again.</p>
    <div v-else class="home-tt-live">
      <div>
        <h3>F1 25 records</h3>
        <ul class="home-records">
          <li v-for="t in tracks" :key="t.key">
            <a :href="link({ season: SEASON, track: t.track })">
              <Outline :src="t.layout" />
              <strong>{{ t.name }}</strong>
              <b>{{ lapTime(t.record.time_ms) }}</b>
              <small>{{ t.record.user.name }}</small>
            </a>
          </li>
        </ul>
      </div>
      <div>
        <h3>Global ranking</h3>
        <ol class="home-ranks">
          <li v-for="r in top" :key="r.user.id" :class="`is-${r.rank}`">
            <a :href="link({ driver: r.user.id })"><b>{{ r.rank }}</b><UserAvatar :user="r.user" :size="r.rank < 4 ? 36 : 26" /><span>{{ r.user.name }}</span><b>{{ points(r.score) }}</b></a>
          </li>
        </ol>
        <a v-if="total" class="home-link" :href="page">All {{ points(total) }} drivers<Icon name="arrow" /></a>
      </div>
    </div>
  </section>
</template>
