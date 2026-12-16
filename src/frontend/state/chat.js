/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/state/chat.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:44..55]
// AI assistant reactive chat store

import { reactive } from "vue";
import { CHAT_DELTA_EVENT, apiChatCancel, apiChatSend, onTauriEvent } from "../lib/ipc.js";

const CHAT_MAX_PROMPT_LEN = 8000;
const CHAT_MAX_HISTORY_CHARS = 32000;
const CHAT_MAX_TURNS = 3;

const chatState = reactive({
  entries: [],
  sending: false,
  error: "",
  remaining: null,
});

let chatMsgSeq = 0;
const nextChatMsgId = () => `msg-${(chatMsgSeq += 1)}`;
let chatCancelled = false;

function buildChatPayload(entries) {
  const payload = [];
  let charCount = 0;
  for (let index = entries.length - 1; index >= 0; index -= 1) {
    const entry = entries[index];
    if (
      payload.length >= CHAT_MAX_TURNS ||
      charCount + entry.content.length > CHAT_MAX_HISTORY_CHARS
    ) {
      break;
    }
    charCount += entry.content.length;
    payload.unshift({
      role: entry.role,
      content: entry.content,
    });
  }
  return payload;
}

async function sendChatMessage(rawText) {
  const prompt = rawText.trim();
  if (!prompt || chatState.sending) {
    return;
  }
  if (prompt.length > CHAT_MAX_PROMPT_LEN) {
    chatState.error = `That message is ${prompt.length.toLocaleString()} characters; the limit is ${CHAT_MAX_PROMPT_LEN.toLocaleString()}.`;
    return;
  }

  chatState.error = "";
  chatCancelled = false;
  chatState.entries.push({
    id: nextChatMsgId(),
    role: "user",
    content: prompt,
  });

  const payload = buildChatPayload(chatState.entries);
  chatState.entries.push({
    id: nextChatMsgId(),
    role: "assistant",
    content: "",
  });

  const replyEntry = chatState.entries[chatState.entries.length - 1];
  chatState.sending = true;
  const unlistenDelta = await onTauriEvent(CHAT_DELTA_EVENT, (chunk) => {
    replyEntry.content += chunk;
  });

  try {
    chatState.remaining = (await apiChatSend(payload)) ?? chatState.remaining;
  } catch (err) {
    chatState.error = err instanceof Error ? err.message : String(err);
  } finally {
    unlistenDelta();
    chatState.sending = false;
    if (!replyEntry.content) {
      const entryIndex = chatState.entries.indexOf(replyEntry);
      if (entryIndex !== -1) {
        chatState.entries.splice(entryIndex, 1);
      }
      if (!chatState.error && !chatCancelled) {
        chatState.error = "The assistant sent an empty reply.";
      }
    }
  }
}

async function cancelChatMessage() {
  if (!chatState.sending) {
    return;
  }
  chatCancelled = true;
  await apiChatCancel();
}

async function retryLastChatMessage() {
  if (chatState.sending) {
    return;
  }
  const lastUserIndex = chatState.entries.map((entry) => entry.role).lastIndexOf("user");
  if (lastUserIndex === -1) {
    return;
  }
  const [lastUserEntry] = chatState.entries.splice(
    lastUserIndex,
    chatState.entries.length - lastUserIndex,
  );
  await sendChatMessage(lastUserEntry.content);
}

function clearChatHistory() {
  chatState.entries.length = 0;
  chatState.error = "";
}

export { chatState, sendChatMessage, cancelChatMessage, retryLastChatMessage, clearChatHistory };
