<script setup>
import { computed, onMounted, reactive, ref, watch } from "vue";
import AppIcon from "./AppIcon.vue";
import SelectField from "./SelectField.vue";
import { useDismiss } from "../composables/useDismiss.js";
import { EXPLORE_SORTS, EXPLORE_SOURCES, fetchExploreScripts } from "../lib/ipc.js";
import { settings } from "../state/settings.js";
import { openScratch, runSource } from "../state/workspace.js";

const scripts = ref([]);
const searchQuery = ref("");
const currentPage = ref(1);
const totalPages = ref(0);
const isLoading = ref(false);
const errorMessage = ref("");
let requestSeq = 0;

const filters = reactive({
  access: "any",
  verified: false,
  universal: false,
  sort: "newest",
});

const filterMenuOpen = ref(false);
const filterEl = ref();

useDismiss(filterEl, () => {
  filterMenuOpen.value = false;
});

const accessOptions = [
  { id: "any", label: "Any access" },
  { id: "free", label: "Free" },
  { id: "key", label: "Key system" },
  { id: "paid", label: "Paid" },
];

const activeSource = computed(() => settings.exploreSource);

const activeSiteName = computed(
  () => EXPLORE_SOURCES.find((source) => source.id === activeSource.value)?.site ?? "",
);

const sourceOptions = EXPLORE_SOURCES.map((source) => ({
  value: source.id,
  label: source.label,
}));

const sortOptions = computed(() =>
  EXPLORE_SORTS.filter((sort) => sort.sources.includes(activeSource.value)).map((sort) => ({
    value: sort.id,
    label: sort.label,
  })),
);

const hasActiveFilters = computed(
  () =>
    filters.access !== "any" ||
    filters.verified ||
    (filters.universal && activeSource.value === "scriptblox"),
);

async function loadScripts(reset) {
  const seq = ++requestSeq;
  isLoading.value = true;
  errorMessage.value = "";
  if (reset) {
    currentPage.value = 1;
    scripts.value = [];
    totalPages.value = 0;
  }
  try {
    const result = await fetchExploreScripts(
      activeSource.value,
      searchQuery.value,
      currentPage.value,
      filters,
    );
    if (seq !== requestSeq) {
      return;
    }
    scripts.value = reset ? result.scripts : [...scripts.value, ...result.scripts];
    totalPages.value = result.totalPages;
  } catch (err) {
    if (seq !== requestSeq) {
      return;
    }
    errorMessage.value = String(err instanceof Error ? err.message : err);
  } finally {
    if (seq === requestSeq) {
      isLoading.value = false;
    }
  }
}

watch(activeSource, () => {
  if (!sortOptions.value.some((option) => option.value === filters.sort)) {
    filters.sort = "newest";
  }
  loadScripts(true);
});

watch(filters, () => void loadScripts(true));

function loadMore() {
  if (isLoading.value || currentPage.value >= totalPages.value) {
    return;
  }
  currentPage.value += 1;
  loadScripts(false);
}

onMounted(() => void loadScripts(true));

function formatViews(count) {
  if (!count) {
    return "0";
  }
  if (count >= 1e6) {
    return `${(count / 1e6).toFixed(1).replace(/\.0$/, "")}M`;
  }
  if (count >= 1e3) {
    return `${(count / 1e3).toFixed(count >= 1e5 ? 0 : 1).replace(/\.0$/, "")}K`;
  }
  return String(count);
}

function hideBrokenImage(event) {
  event.target.style.visibility = "hidden";
}

function executeScript(item) {
  runSource(item.script ?? "");
}

function openScriptInTab(item) {
  openScratch(item.title || "script.luau", item.script ?? "");
}
</script>

<template>
  <div class="explore">
    <div class="inner">
      <header class="head">
        <div>
          <h1>Explore Scripts</h1>
          <p>Scripts from {{ activeSiteName }}.</p>
        </div>
        <div class="tools">
          <SelectField
            v-model="settings.exploreSource"
            class="source"
            :options="sourceOptions"
            aria-label="Script source"
          />
          <form class="search" @submit.prevent="loadScripts(true)">
            <AppIcon class="search-glyph" name="search" :size="16" />
            <input
              v-model="searchQuery"
              class="search-input"
              placeholder="Search scripts…"
              spellcheck="false"
            />
          </form>
          <SelectField
            v-model="filters.sort"
            class="sort"
            :options="sortOptions"
            prefix="Sort"
            aria-label="Sort"
          />
          <div ref="filterEl" class="filter">
            <button
              :class="['filter-button', { 'is-open': filterMenuOpen, 'is-active': hasActiveFilters }]"
              @click="filterMenuOpen = !filterMenuOpen"
            >
              <AppIcon name="sliders" :size="15" />
              <span>Filters</span>
            </button>
            <Transition name="drop">
              <div v-if="filterMenuOpen" class="menu filter-menu">
                <button
                  v-for="option in accessOptions"
                  :key="option.id"
                  class="menu-item"
                  @click="filters.access = option.id"
                >
                  <AppIcon
                    class="check"
                    name="check"
                    :size="14"
                    :style="{ opacity: filters.access === option.id ? 1 : 0 }"
                  />
                  {{ option.label }}
                </button>
                <div class="menu-separator" />
                <button class="menu-item" @click="filters.verified = !filters.verified">
                  <AppIcon
                    class="check"
                    name="check"
                    :size="14"
                    :style="{ opacity: filters.verified ? 1 : 0 }"
                  />
                  Verified only
                </button>
                <button
                  v-if="activeSource === 'scriptblox'"
                  class="menu-item"
                  @click="filters.universal = !filters.universal"
                >
                  <AppIcon
                    class="check"
                    name="check"
                    :size="14"
                    :style="{ opacity: filters.universal ? 1 : 0 }"
                  />
                  Universal only
                </button>
              </div>
            </Transition>
          </div>
        </div>
      </header>
      <p v-if="errorMessage" class="notice is-error">{{ errorMessage }}</p>
      <div v-if="scripts.length" class="grid">
        <article v-for="item in scripts" :key="item.id" class="card">
          <div class="thumb">
            <img
              v-if="item.image"
              :src="item.image"
              alt=""
              loading="lazy"
              @error="hideBrokenImage"
            />
            <div class="badges">
              <span class="pill">
                <AppIcon :name="item.key ? 'key' : 'check'" :size="12" />
                <span>{{ item.key ? "Key" : "Keyless" }}</span>
              </span>
              <span v-if="item.universal" class="pill">
                <AppIcon name="globe" :size="12" />
                <span>Universal</span>
              </span>
              <span v-if="item.patched" class="pill">Patched</span>
              <span v-if="item.paid" class="pill">Paid</span>
            </div>
            <span class="pill views">
              <AppIcon name="eye" :size="13" />
              <span>{{ formatViews(item.views) }}</span>
            </span>
          </div>
          <div class="body">
            <h2 v-tooltip="item.title" class="title">
              <span class="title-text">{{ item.title }}</span>
              <AppIcon v-if="item.verified" class="verified" name="check" :size="14" />
            </h2>
            <p class="game">{{ item.game }}</p>
          </div>
          <div class="action-pill">
            <button
              v-tooltip="'Run on the attached client'"
              class="act act-run"
              @click="executeScript(item)"
            >
              <AppIcon name="play" :size="14" filled />
              <span>Execute</span>
            </button>
            <button
              v-tooltip="'Open in a new tab'"
              class="act act-open"
              @click="openScriptInTab(item)"
            >
              <AppIcon name="open" :size="14" />
              <span>Open</span>
            </button>
          </div>
        </article>
      </div>
      <p v-else-if="!isLoading && !errorMessage" class="notice">No scripts found.</p>
      <div class="foot">
        <p v-if="isLoading" class="notice">Loading…</p>
        <button
          v-else-if="scripts.length && currentPage < totalPages"
          class="chip-button"
          @click="loadMore()"
        >
          Load more
        </button>
      </div>
    </div>
  </div>
</template>

<style scoped>
.explore {
  flex: 1;
  min-height: 0;
  overflow-y: auto;
  scrollbar-gutter: stable;
  background-color: var(--bg-editor);
}

.inner {
  max-width: 1040px;
  margin: 0 auto;
  padding: 30px 28px 40px;
}

.head {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 16px;
  flex-wrap: wrap;
  margin-bottom: 24px;
}

.head h1 {
  margin: 0;
  font-size: 32px;
  font-weight: 600;
  letter-spacing: -0.01em;
}

.head p {
  margin: 8px 0 0;
  color: var(--text-muted);
  font-size: 15px;
}

.tools {
  display: flex;
  align-items: center;
  gap: 8px;
  flex: none;
}

.source {
  min-width: 0;
  width: 140px;
}

.sort {
  min-width: 0;
  width: max-content;
}

.tools :deep(.trigger) {
  height: 38px;
}

.tools :deep(.list) {
  top: 42px;
}

.search {
  position: relative;
  display: flex;
  align-items: center;
  width: 240px;
}

.filter {
  position: relative;
  display: flex;
  flex: none;
}

.filter-button {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  height: 38px;
  padding: 0 12px 0 10px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background-color: var(--bg-input);
  color: var(--text);
  font-size: 14px;
  transition:
    border-color 0.12s ease,
    color 0.12s ease;
}

.filter-button svg {
  color: var(--text-muted);
}

.filter-button:hover,
.filter-button.is-open {
  border-color: var(--border-strong);
}

.filter-button.is-active,
.filter-button.is-active svg {
  color: var(--accent);
}

.filter-menu {
  top: 42px;
  right: 0;
  min-width: 160px;
  width: max-content;
}

.search-glyph {
  position: absolute;
  left: 11px;
  color: var(--text-faint);
  pointer-events: none;
}

.search-input {
  width: 100%;
  height: 38px;
  padding: 0 12px 0 34px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background-color: var(--bg-input);
  font-size: 14px;
  outline: none;
}

.search-input:focus {
  border-color: var(--accent);
}

.grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(240px, 1fr));
  gap: 14px;
}

.card {
  display: flex;
  flex-direction: column;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background-color: var(--bg-elevated);
  overflow: hidden;
  transition: border-color 0.12s ease;
}

.card:hover {
  border-color: var(--border-strong);
}

.thumb {
  position: relative;
  aspect-ratio: 16 / 9;
  background-color: var(--bg-app);
}

.thumb img {
  width: 100%;
  height: 100%;
  object-fit: cover;
  display: block;
}

.pill {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  height: 19px;
  padding: 0 8px;
  border-radius: 999px;
  background-color: #0006;
  backdrop-filter: blur(7px);
  -webkit-backdrop-filter: blur(7px);
  color: #fff;
  font-size: 12px;
  line-height: 1;
  white-space: nowrap;
}

.pill > svg {
  transform: translateY(0.75px);
}

.badges {
  position: absolute;
  left: 8px;
  top: 8px;
  display: flex;
  flex-wrap: wrap;
  gap: 5px;
  max-width: calc(100% - 16px);
}

.views {
  position: absolute;
  right: 8px;
  bottom: 8px;
}

.body {
  display: flex;
  flex-direction: column;
  gap: 4px;
  padding: 11px 12px 8px;
  flex: 1;
}

.title {
  display: flex;
  align-items: flex-start;
  gap: 5px;
  margin: 0;
  font-size: 14px;
  font-weight: 550;
  line-height: 1.35;
}

.title-text {
  display: -webkit-box;
  -webkit-line-clamp: 2;
  -webkit-box-orient: vertical;
  overflow: hidden;
}

.verified {
  flex: none;
  color: var(--accent);
  margin-top: 2px;
}

.game {
  margin: 0;
  color: var(--text-muted);
  font-size: 12.5px;
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.action-pill {
  display: flex;
  gap: 4px;
  height: 35px;
  margin: 0 12px 12px;
  padding: 3px;
  border-radius: 12px;
  background-color: var(--bg-app);
}

.act {
  flex: 1;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  border-radius: 8px;
  font-size: 13px;
  font-weight: 550;
  line-height: 1;
  transition: background-color 0.12s ease;
}

.act > span {
  line-height: 1;
  transform: translateY(-1.5px);
}

.act-run {
  background-color: var(--accent);
  color: var(--on-accent);
}

.act-run:hover {
  background-color: var(--accent-hover);
}

.act-open {
  color: var(--text);
}

.act-open:hover {
  background-color: var(--bg-hover);
}

.foot {
  display: flex;
  justify-content: center;
  margin-top: 22px;
}

.notice {
  margin: 0;
  padding: 8px 0;
  color: var(--text-muted);
  font-size: 14px;
  text-align: center;
}

.notice.is-error {
  color: var(--danger);
}
</style>
