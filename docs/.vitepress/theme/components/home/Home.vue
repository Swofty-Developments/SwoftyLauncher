<script setup lang="ts">
import { computed, onMounted, ref } from "vue";
import { useData } from "vitepress";
import Icon from "../Icon.vue";
import DownloadButton from "../DownloadButton.vue";
import SiteFooter from "../../site/SiteFooter.vue";
import SiteHeader from "../../site/SiteHeader.vue";
import GameVisual from "./GameVisual.vue";
import HomeTimeTrial from "./HomeTimeTrial.vue";
import ScreenTour from "./ScreenTour.vue";
import { useLinks } from "../../links";
import { data } from "../../home.data";
import { read } from "../../site/api";
import { atLeast, short, whole } from "./format";

const { frontmatter: fm } = useData();
const { to, asset, rel } = useLinks();
const hero = computed(() => fm.value.hero ?? {});
const gameList = computed(() => fm.value.games?.list ?? []);
const online = ref(data.players.online);

const stats = [
  { value: atLeast(data.players.month), label: "players in the last 30 days" },
  { value: atLeast(data.players.day), label: "players a day" },
  { value: short(data.addons.downloads), label: "addon downloads" },
  { value: whole(data.addons.total), label: `addons from ${data.addons.creators} creators` },
  { value: atLeast(data.timeTrial.laps), label: "Time Trial laps" },
];

const text = (s: string) =>
  s
    .replaceAll("{addons}", whole(data.addons.total))
    .replaceAll("{creators}", whole(data.addons.creators))
    .replaceAll("{downloads}", short(data.addons.downloads));

onMounted(async () => {
  const total = (await read("/v1/stats?range=24h").catch(() => null))?.online?.total;
  if (total > 0) online.value = total;
});
</script>

<template>
  <div class="sw home">
    <SiteHeader />
    <main>
      <header class="home-hero">
        <div class="home-hero-text">
          <h1>{{ hero.name }}</h1>
          <div>
            <p v-html="hero.text" />
            <div id="download" class="home-actions">
              <DownloadButton v-bind="hero.download" />
              <a class="home-link" :href="to(hero.download.manual)">Installation guide<Icon name="arrow" /></a>
            </div>
            <p class="home-quiet"><b>{{ whole(online) }}</b> players currently online. Version {{ data.version }}.</p>
          </div>
        </div>
        <ScreenTour :scenes="fm.showcase" />
      </header>

      <dl class="home-stats">
        <div v-for="s in stats" :key="s.label"><dt>{{ s.label }}</dt><dd>{{ s.value }}</dd></div>
      </dl>

      <HomeTimeTrial />

      <section id="multiplayer" class="home-section home-mp" data-section="multiplayer" aria-labelledby="home-mp-title">
        <header class="home-head">
          <h2 id="home-mp-title" v-html="fm.multiplayer.title" />
          <p>{{ fm.multiplayer.text }}</p>
          <p class="home-quiet" v-html="fm.multiplayer.note" />
        </header>
        <img
          class="home-shot"
          :src="asset('/home/shots/multiplayer-1280.webp')"
          :srcset="`${asset('/home/shots/multiplayer-1280.webp')} 1280w, ${asset('/home/shots/multiplayer.webp')} 2560w`"
          sizes="(min-width: 1100px) 860px, 94vw"
          alt="A multiplayer room with six players in the lobby and the steps to join the race"
          width="1280"
          height="800"
          loading="lazy"
        />
        <ul class="home-points">
          <li v-for="f in fm.multiplayer.features" :key="f.title"><h3>{{ f.title }}</h3><p>{{ f.text }}</p></li>
          <li v-for="o in fm.multiplayer.others" :key="o.game"><h3>{{ o.game }}</h3><p>{{ o.text }} <a :href="to(o.link)">Read more</a></p></li>
        </ul>
      </section>

      <section id="addons" class="home-section home-addons" data-section="addons" aria-labelledby="home-addons-title">
        <header class="home-head">
          <h2 id="home-addons-title" v-html="text(fm.addons.title)" />
          <p v-html="text(fm.addons.text)" />
          <div class="home-actions">
            <a class="sw-btn sw-btn--go" :href="to('/addons/')">Browse addons</a>
            <a v-for="a in fm.addons.actions" :key="a.text" class="sw-btn" :href="to(a.link)">{{ a.text }}</a>
          </div>
        </header>
        <ul class="home-addon-list">
          <li v-for="a in data.addons.top.slice(0, 12)" :key="a.id">
            <a :href="`${to('/addons/')}?addon=${encodeURIComponent(a.id)}`">
              <img :src="asset(a.icon)" alt="" width="56" height="56" loading="lazy" />
              <span><strong>{{ a.name }}</strong><small>{{ a.author }}</small></span>
              <b>{{ short(a.downloads) }}</b>
            </a>
          </li>
        </ul>
      </section>

      <section id="games" class="home-section home-games" data-section="games" aria-labelledby="home-games-title">
        <header class="home-head"><h2 id="home-games-title" v-html="fm.games.title" /></header>
        <article v-for="g in gameList" :id="`game-${g.id}`" :key="g.id">
          <header>
            <img :src="asset(g.art)" alt="" width="88" height="88" loading="lazy" />
            <div>
              <h3>{{ g.name }}</h3>
              <p>{{ text(g.summary) }}</p>
            </div>
            <a class="sw-btn" :href="to(g.docs)">{{ g.docsText }}</a>
          </header>
          <ScreenTour v-if="g.shots" :scenes="g.shots" :label="`Screenshots of the ${g.name} DB Editor`" tabs="DB Editor sections" lazy />
          <GameVisual v-else :kind="g.visual" />
          <ul class="home-points">
            <li v-for="f in g.features" :key="f.title">
              <h4><a v-if="f.link" :href="to(f.link)">{{ f.title }}</a><template v-else>{{ f.title }}</template></h4>
              <p>{{ text(f.text) }}</p>
            </li>
          </ul>
        </article>
      </section>

      <section class="home-section home-creators" data-section="publish" aria-labelledby="home-creators-title">
        <div>
          <header class="home-head">
            <h2 id="home-creators-title" v-html="fm.creators.title" />
            <p v-html="fm.creators.text" />
          </header>
          <ul class="home-ticks"><li v-for="p in fm.creators.points" :key="p">{{ p }}</li></ul>
          <div class="home-actions">
            <a v-for="a in fm.creators.actions" :key="a.text" class="sw-btn" :class="{ 'sw-btn--go': a.link === '/publish/' }" :href="to(a.link)" :rel="rel(a.link)">{{ a.text }}</a>
          </div>
        </div>
        <div class="home-code vp-doc"><slot name="code" /></div>
      </section>

      <section class="home-section home-end" aria-labelledby="home-end-title">
        <h2 id="home-end-title" v-html="fm.cta.title" />
        <DownloadButton v-bind="hero.download" />
        <ol>
          <li v-for="s in fm.steps" :key="s.title"><h3>{{ s.title }}</h3><p>{{ s.text }}</p></li>
        </ol>
        <p class="home-quiet"><span v-for="p in fm.platforms" :key="p.text"><Icon :name="p.icon" />{{ p.text }}</span></p>
      </section>
    </main>
    <SiteFooter />
  </div>
</template>
