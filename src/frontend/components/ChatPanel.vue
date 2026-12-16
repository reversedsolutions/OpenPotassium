<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/ChatPanel.vue (original __name: chat_panel, scopeId: data-v-a0128dcb)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { nextTick, onBeforeUnmount, onMounted, ref, watch } from "vue";
import { openUrl } from "@tauri-apps/plugin-opener";
import AppIcon from "./AppIcon.vue";
import CodeBlock from "./CodeBlock.vue";
import { renderMarkdown, splitMarkdownSegments } from "../lib/markdown.js";
import {
  cancelChatMessage,
  chatState,
  clearChatHistory,
  retryLastChatMessage,
  sendChatMessage,
} from "../state/chat.js";

const MAX_INPUT_HEIGHT_PX = 140;

const draftMessage = ref("");
const isComposerFocused = ref(false);
const scroller = ref();
const input = ref();

function autoResizeInput() {
  const textareaEl = input.value;
  if (!textareaEl || textareaEl.clientWidth === 0) {
    return;
  }
  textareaEl.style.height = "auto";
  textareaEl.style.height = `${Math.min(textareaEl.scrollHeight, MAX_INPUT_HEIGHT_PX)}px`;
}

function scrollToBottom() {
  const scrollerEl = scroller.value;
  if (scrollerEl) {
    scrollerEl.scrollTop = scrollerEl.scrollHeight;
  }
}

watch(
  () => [chatState.entries.length, chatState.sending],
  () => void nextTick(scrollToBottom),
);

async function submitPrompt() {
  if (!draftMessage.value.trim() || chatState.sending) {
    return;
  }
  const messageText = draftMessage.value;
  draftMessage.value = "";
  await nextTick(autoResizeInput);
  await sendChatMessage(messageText);
  input.value?.focus();
}

function handleComposerKeydown(event) {
  if (event.key === "Enter" && !event.shiftKey) {
    event.preventDefault();
    submitPrompt();
  }
}

function handleTranscriptClick(event) {
  const anchor = event.target.closest("a");
  if (!anchor) {
    return;
  }
  event.preventDefault();
  const href = anchor.getAttribute("href");
  if (href && /^(https?:|mailto:)/i.test(href)) {
    openUrl(href);
  }
}

let inputResizeObserver;
let lastInputWidth = 0;

onMounted(() => {
  const textareaEl = input.value;
  if (!textareaEl) {
    return;
  }
  inputResizeObserver = new ResizeObserver(() => {
    const currentWidth = textareaEl.clientWidth;
    if (currentWidth !== lastInputWidth) {
      lastInputWidth = currentWidth;
      autoResizeInput();
    }
  });
  inputResizeObserver.observe(textareaEl);
});

onBeforeUnmount(() => inputResizeObserver?.disconnect());

defineExpose({
  focus: () => input.value?.focus(),
});
</script>

<template>
  <section class="chat">
    <div ref="scroller" class="transcript selectable" @click="handleTranscriptClick">
      <article
        v-for="entry in chatState.entries"
        :key="entry.id"
        :class="['turn', `is-${entry.role}`]"
      >
        <div v-if="entry.role === 'user'" class="said">{{ entry.content }}</div>
        <div v-else class="reply">
          <div v-if="!entry.content" class="thinking">Thinking</div>
          <template
            v-for="(segment, index) in splitMarkdownSegments(entry.content)"
            :key="index"
          >
            <CodeBlock v-if="segment.code" :code="segment.text" :lang="segment.lang" />
            <div v-else class="markdown" v-html="renderMarkdown(segment.text)" />
          </template>
        </div>
      </article>
    </div>
    <form class="composer" @submit.prevent="submitPrompt">
      <div v-if="chatState.error" :class="['error', { 'is-focused': isComposerFocused }]">
        <AppIcon name="triangle-alert" :size="13" />
        <span class="error-text">{{ chatState.error }}</span>
        <button class="retry" :disabled="chatState.sending" @click="retryLastChatMessage()">
          Try again
        </button>
      </div>
      <div
        :class="[
          'composer-box',
          { 'is-focused': isComposerFocused, 'has-error': chatState.error },
        ]"
      >
        <textarea
          ref="input"
          v-model="draftMessage"
          class="composer-input"
          rows="1"
          placeholder="Ask the assistant…"
          spellcheck="false"
          :disabled="chatState.sending"
          @keydown="handleComposerKeydown"
          @input="autoResizeInput"
          @focus="isComposerFocused = true"
          @blur="isComposerFocused = false"
        />
        <div class="composer-foot">
          <span v-if="chatState.remaining" class="allowance">
            {{
              chatState.remaining.percent != null
                ? `${chatState.remaining.percent}%`
                : chatState.remaining.messages
            }}
            left today
          </span>
          <span v-else class="allowance" />
          <button
            v-if="chatState.entries.length"
            v-tooltip="'Clear conversation'"
            type="button"
            class="clear-chat"
            @click="clearChatHistory()"
          >
            <AppIcon name="ban" :size="14" />
          </button>
          <button
            v-if="chatState.sending"
            v-tooltip="'Stop generating'"
            class="send is-stop"
            type="button"
            @click="cancelChatMessage()"
          >
            <AppIcon name="x" :size="15" />
          </button>
          <button
            v-else
            v-tooltip="'Send (Enter)'"
            class="send"
            type="submit"
            :disabled="!draftMessage.trim()"
          >
            <AppIcon name="chevron-up" :size="16" />
          </button>
        </div>
      </div>
    </form>
  </section>
</template>

<style scoped>
.chat {
  display: flex;
  flex-direction: column;
  flex: 1;
  min-width: 0;
  min-height: 0;
  background-color: var(--bg-editor);
}

.turn,
.composer {
  width: 100%;
  max-width: 900px;
  margin-left: auto;
  margin-right: auto;
}

.transcript {
  display: flex;
  flex-direction: column;
  gap: 16px;
  flex: 1;
  min-height: 0;
  padding: 16px 18px;
  overflow-y: auto;
  overscroll-behavior: contain;
}

.turn {
  display: flex;
  flex-direction: column;
  min-width: 0;
}

.turn.is-user {
  align-items: flex-end;
}

.turn.is-assistant {
  align-items: stretch;
}

.said {
  max-width: 85%;
  padding: 9px 13px;
  border-radius: 14px;
  background-color: var(--bg-hover);
  color: var(--text);
  font-size: 15px;
  line-height: 1.5;
  white-space: pre-wrap;
  overflow-wrap: anywhere;
  text-align: left;
}

.reply {
  min-width: 0;
  color: var(--text);
  font-size: 15px;
  line-height: 1.6;
}

.markdown :deep(p) {
  margin: 0 0 10px;
  overflow-wrap: anywhere;
}

.markdown :deep(p:last-child) {
  margin-bottom: 0;
}

.markdown :deep(ul),
.markdown :deep(ol) {
  margin: 0 0 10px;
  padding-left: 20px;
}

.markdown :deep(li) {
  margin: 3px 0;
}

.markdown :deep(h1),
.markdown :deep(h2),
.markdown :deep(h3) {
  margin: 14px 0 6px;
  font-size: 15px;
  font-weight: 600;
}

.markdown :deep(code) {
  padding: 1.5px 5px;
  border-radius: 4px;
  background-color: var(--bg-active);
  font-family: var(--font-mono);
  font-size: 0.88em;
  overflow-wrap: anywhere;
}

.markdown :deep(pre) {
  margin: 10px 0;
  padding: 10px 11px;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background-color: var(--bg-editor);
  overflow-x: auto;
}

.markdown :deep(pre code) {
  padding: 0;
  border-radius: 0;
  background: none;
  font-size: 12.5px;
}

.markdown :deep(a) {
  color: var(--accent);
}

.thinking {
  display: inline-block;
  font-size: 15px;
  line-height: 1.6;
  background-image: linear-gradient(
    90deg,
    var(--text-faint) 30%,
    var(--text) 50%,
    var(--text-faint) 70%
  );
  background-size: 200% 100%;
  -webkit-background-clip: text;
  background-clip: text;
  color: transparent;
  animation: thinking 1.6s linear infinite;
}

@keyframes thinking {
  0% {
    background-position: 150% 0;
  }
  to {
    background-position: -50% 0;
  }
}

@media (prefers-reduced-motion: reduce) {
  .thinking {
    animation: none;
    background-image: none;
    color: var(--text-muted);
  }
}

.error {
  display: flex;
  align-items: center;
  gap: 9px;
  flex: none;
  padding: 8px 14px;
  border: 1px solid var(--border);
  border-bottom: none;
  border-radius: var(--radius-md) var(--radius-md) 0 0;
  background-color: color-mix(in srgb, var(--danger) 6%, var(--bg-input));
  color: var(--text-muted);
  font-size: 13px;
  line-height: 1.45;
  transition: border-color 0.12s ease;
}

.error.is-focused {
  border-color: var(--border-strong);
}

.composer-box.has-error {
  border-top: none;
  border-top-left-radius: 0;
  border-top-right-radius: 0;
}

.error svg {
  flex: none;
  color: var(--danger);
}

.error-text {
  flex: 1;
  min-width: 0;
}

.retry {
  flex: none;
  margin-left: 2px;
  color: var(--text);
  font-size: 12.5px;
  text-decoration: underline;
  text-underline-offset: 3px;
  white-space: nowrap;
}

.retry:hover:not(:disabled) {
  color: var(--accent);
}

.retry:disabled {
  opacity: 0.4;
  cursor: default;
}

.composer {
  flex: none;
  padding: 0 18px 16px;
}

.composer-box {
  display: flex;
  flex-direction: column;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background-color: var(--bg-input);
  transition: border-color 0.12s ease;
}

.composer-box.is-focused {
  border-color: var(--border-strong);
}

.composer-input {
  display: block;
  width: 100%;
  min-height: 36px;
  max-height: 140px;
  padding: 11px 12px 2px;
  border: none;
  background: none;
  color: var(--text);
  font-family: var(--font-ui);
  font-size: 15px;
  line-height: 1.5;
  resize: none;
  overflow-y: auto;
}

.composer-input:focus {
  outline: none;
}

.composer-input:disabled {
  opacity: 0.6;
}

.composer-foot {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 0 7px 7px 12px;
}

.allowance {
  flex: 1;
  min-width: 0;
  color: var(--text-faint);
  font-size: 11.5px;
}

.clear-chat {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: none;
  width: 28px;
  height: 28px;
  border-radius: 50%;
  color: var(--text-faint);
  transition:
    color 0.12s ease,
    background-color 0.12s ease;
}

.clear-chat:hover {
  color: var(--text);
  background-color: var(--bg-hover);
}

.send {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  flex: none;
  width: 28px;
  height: 28px;
  border-radius: 50%;
  background-color: var(--accent);
  color: var(--on-accent);
  transition: opacity 0.12s ease;
}

.send:disabled {
  opacity: 0.3;
  cursor: default;
}

.send.is-stop {
  background-color: var(--bg-active);
  color: var(--text);
}

.send.is-stop:hover {
  background-color: var(--bg-hover);
}
</style>
