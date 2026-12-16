<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/LoginView.vue (original __name: login, scopeId: data-v-d3f36310)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed, onMounted, ref } from "vue";
import AppIcon from "./AppIcon.vue";
import { apiLogin } from "../lib/ipc.js";

const emit = defineEmits(["login"]);

const username = ref("");
const password = ref("");
const errorMessage = ref("");
const isSubmitting = ref(false);
const showPassword = ref(false);
const usernameEl = ref();

const canSubmit = computed(() => username.value.trim().length > 0 && !isSubmitting.value);

onMounted(() => usernameEl.value?.focus());

async function submitLogin() {
  if (!canSubmit.value) {
    return;
  }
  const trimmedUsername = username.value.trim();
  errorMessage.value = "";
  isSubmitting.value = true;
  try {
    await apiLogin(trimmedUsername, password.value);
    emit("login", trimmedUsername);
  } catch (err) {
    errorMessage.value = String(err instanceof Error ? err.message : err);
  } finally {
    isSubmitting.value = false;
  }
}
</script>

<template>
  <main class="auth">
    <section class="card">
      <header class="brand">
        <h1>Potassium</h1>
        <p>Sign in to continue.</p>
      </header>
      <form class="form" @submit.prevent="submitLogin">
        <div class="control">
          <AppIcon class="lead" name="user" :size="16" />
          <input
            ref="usernameEl"
            v-model="username"
            class="field"
            placeholder="Username"
            aria-label="Username"
            autocomplete="username"
            spellcheck="false"
            :disabled="isSubmitting"
          />
        </div>
        <div class="control">
          <AppIcon class="lead" name="key" :size="16" />
          <input
            v-model="password"
            class="field has-trail"
            :type="showPassword ? 'text' : 'password'"
            placeholder="Password"
            aria-label="Password"
            autocomplete="current-password"
            :disabled="isSubmitting"
          />
          <button
            v-if="password"
            v-tooltip="showPassword ? 'Hide password' : 'Show password'"
            class="trail"
            type="button"
            tabindex="-1"
            :aria-label="showPassword ? 'Hide password' : 'Show password'"
            @click="showPassword = !showPassword"
          >
            <AppIcon :name="showPassword ? 'ban' : 'eye'" :size="15" />
          </button>
        </div>
        <Transition name="err">
          <p v-if="errorMessage" class="error">
            <AppIcon name="ban" :size="14" />
            <span>{{ errorMessage }}</span>
          </p>
        </Transition>
        <button :class="['submit', { 'is-busy': isSubmitting }]" type="submit" :disabled="!canSubmit">
          <span v-if="isSubmitting" class="spinner" aria-hidden="true" />
          Sign in
        </button>
      </form>
    </section>
  </main>
</template>

<style scoped>
.auth {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: center;
  flex: 1;
  min-height: 0;
  padding: 24px;
  overflow: hidden;
  color: #f2f0f7;
}

.card {
  position: relative;
  width: 100%;
  max-width: 348px;
  padding: 28px 26px 26px;
  border: 1px solid rgba(255, 255, 255, 0.22);
  border-radius: 14px;
  background-color: #18162280;
  -webkit-backdrop-filter: blur(22px) saturate(1.1);
  backdrop-filter: blur(22px) saturate(1.1);
  box-shadow: 0 24px 70px #00000073;
  animation: card-in 0.22s cubic-bezier(0.33, 1, 0.68, 1);
}

@keyframes card-in {
  0% {
    opacity: 0;
    transform: translateY(6px);
  }
}

.brand {
  text-align: center;
  margin-bottom: 22px;
}

.brand h1 {
  margin: 0;
  font-size: 27px;
  font-weight: 600;
  letter-spacing: -0.01em;
}

.brand p {
  margin: 5px 0 0;
  color: #c9c6d6;
  font-size: 14px;
}

.form {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.control {
  position: relative;
  display: flex;
  align-items: center;
}

.lead {
  position: absolute;
  left: 12px;
  color: #a9a6b8;
  pointer-events: none;
  transition: color 0.12s ease;
}

.control:focus-within .lead {
  color: #d5d2e0;
}

.control .field {
  height: 40px;
  padding-left: 36px;
  border-color: #ffffff29;
  background-color: #0a08108c;
  color: #f2f0f7;
}

.control .field::placeholder {
  color: #a9a6b8;
}

.control .field.has-trail {
  padding-right: 38px;
}

.control .field:focus {
  border-color: var(--accent);
  box-shadow: 0 0 0 3px var(--accent-soft);
}

.field:disabled {
  opacity: 0.6;
  cursor: default;
}

.trail {
  position: absolute;
  right: 5px;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 28px;
  height: 28px;
  border-radius: var(--radius-sm);
  color: var(--text-faint);
  transition:
    background-color 0.12s ease,
    color 0.12s ease;
}

.trail:hover {
  background-color: var(--bg-hover);
  color: var(--text);
}

.error {
  display: flex;
  align-items: flex-start;
  gap: 7px;
  margin: 0;
  color: var(--danger);
  font-size: 13px;
  line-height: 1.45;
}

.error svg {
  flex: none;
  margin-top: 2px;
}

.submit {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 8px;
  height: 40px;
  margin-top: 6px;
  border-radius: var(--radius-sm);
  background-color: var(--accent);
  color: var(--on-accent);
  font-size: 15px;
  font-weight: 550;
  transition: background-color 0.12s ease;
}

.submit:hover:not(:disabled) {
  background-color: var(--accent-hover);
}

.submit:disabled {
  cursor: default;
}

.submit:disabled:not(.is-busy) {
  background-color: #ffffff1a;
  color: #dcd9e6;
}

.err-enter-active,
.err-leave-active {
  transition:
    opacity 0.14s ease,
    transform 0.14s ease;
}

.err-enter-from,
.err-leave-to {
  opacity: 0;
  transform: translateY(-3px);
}

@media (prefers-reduced-motion: reduce) {
  .card {
    animation: none;
  }
  .err-enter-active,
  .err-leave-active {
    transition: none;
  }
}
</style>
