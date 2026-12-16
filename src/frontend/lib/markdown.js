/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/lib/markdown.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:25..43]
// Custom lightweight Markdown renderer & fenced-code splitter

const HTML_ESCAPES = {
  "&": "&amp;",
  "<": "&lt;",
  ">": "&gt;",
  '"': "&quot;",
  "'": "&#39;",
};

const escapeHtml = (text) => text.replace(/[&<>"']/g, (ch) => HTML_ESCAPES[ch]);

function sanitizeUrl(rawUrl) {
  const trimmed = rawUrl.trim();
  return /^(https?:|mailto:)/i.test(trimmed) || /^[^:]*$/.test(trimmed) || trimmed.startsWith("#")
    ? trimmed
    : null;
}

function renderExternalLink(labelHtml, rawUrl) {
  const safeUrl = sanitizeUrl(rawUrl);
  return safeUrl ? `<a href="${safeUrl}" data-external>${labelHtml}</a>` : labelHtml;
}

function renderInlineMarkdown(text) {
  return text
    .replace(/!\[([^\]]*)\]\(([^)\s]+)[^)]*\)/g, (_match, alt, href) =>
      renderExternalLink(alt || href, href),
    )
    .replace(/\[([^\]]+)\]\(([^)\s]+)[^)]*\)/g, (_match, label, href) =>
      renderExternalLink(label, href),
    )
    .replace(/&lt;(https?:\/\/[^\s&]+)&gt;/g, (_match, href) => renderExternalLink(href, href))
    .replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>")
    .replace(/__([^_]+)__/g, "<strong>$1</strong>")
    .replace(/(^|[^*])\*([^*]+)\*/g, "$1<em>$2</em>")
    .replace(/(^|[^\w_])_([^_]+)_/g, "$1<em>$2</em>")
    .replace(/~~([^~]+)~~/g, "<del>$1</del>");
}

function renderInlineWithCode(text) {
  return text
    .split(/(`+[^`]*?`+)/g)
    .map((segment, index) =>
      index % 2 === 0
        ? renderInlineMarkdown(escapeHtml(segment))
        : `<code>${escapeHtml(segment.replace(/^`+|`+$/g, ""))}</code>`,
    )
    .join("");
}

const BLANK_LINE_RE = /^\s*$/;
const FENCE_RE = /^\s{0,3}(```+|~~~+)\s*(\S*)/;
const HEADING_RE = /^\s{0,3}(#{1,6})\s+(.*?)\s*#*\s*$/;
const HR_RE = /^\s{0,3}([-*_])\s*(?:\1\s*){2,}$/;
const BLOCKQUOTE_RE = /^\s{0,3}>\s?/;
const UL_RE = /^(\s*)([-*+])\s+(.*)$/;
const OL_RE = /^(\s*)(\d{1,9})[.)]\s+(.*)$/;
const TABLE_SEP_RE = /^\s*\|?\s*:?-{1,}:?\s*(\|\s*:?-{1,}:?\s*)*\|?\s*$/;

const matchListItem = (line) => UL_RE.exec(line) ?? OL_RE.exec(line);

const splitTableRow = (line) =>
  line
    .replace(/^\s*\|/, "")
    .replace(/\|\s*$/, "")
    .split("|")
    .map((cell) => cell.trim());

function renderMarkdownBlocks(lines) {
  const htmlParts = [];
  let lineIndex = 0;

  while (lineIndex < lines.length) {
    const line = lines[lineIndex];
    if (BLANK_LINE_RE.test(line)) {
      lineIndex += 1;
      continue;
    }

    const fenceMatch = FENCE_RE.exec(line);
    if (fenceMatch) {
      const fenceChar = fenceMatch[1][0];
      const codeLines = [];
      lineIndex += 1;
      while (
        lineIndex < lines.length &&
        !new RegExp(`^\\s{0,3}${fenceChar}{3,}\\s*$`).test(lines[lineIndex])
      ) {
        codeLines.push(lines[lineIndex]);
        lineIndex += 1;
      }
      lineIndex += 1;
      const langAttr = fenceMatch[2] ? ` data-lang="${escapeHtml(fenceMatch[2])}"` : "";
      htmlParts.push(`<pre${langAttr}><code>${escapeHtml(codeLines.join("\n"))}</code></pre>`);
      continue;
    }

    if (HR_RE.test(line)) {
      htmlParts.push("<hr>");
      lineIndex += 1;
      continue;
    }

    const headingMatch = HEADING_RE.exec(line);
    if (headingMatch) {
      const level = headingMatch[1].length;
      htmlParts.push(`<h${level}>${renderInlineWithCode(headingMatch[2])}</h${level}>`);
      lineIndex += 1;
      continue;
    }

    if (BLOCKQUOTE_RE.test(line)) {
      const quoteLines = [];
      while (lineIndex < lines.length && !BLANK_LINE_RE.test(lines[lineIndex])) {
        quoteLines.push(lines[lineIndex].replace(BLOCKQUOTE_RE, ""));
        lineIndex += 1;
      }
      htmlParts.push(`<blockquote>${renderMarkdownBlocks(quoteLines)}</blockquote>`);
      continue;
    }

    if (line.includes("|") && lineIndex + 1 < lines.length && TABLE_SEP_RE.test(lines[lineIndex + 1])) {
      const headerCells = splitTableRow(line);
      lineIndex += 2;
      const bodyRows = [];
      while (
        lineIndex < lines.length &&
        lines[lineIndex].includes("|") &&
        !BLANK_LINE_RE.test(lines[lineIndex])
      ) {
        bodyRows.push(splitTableRow(lines[lineIndex]));
        lineIndex += 1;
      }
      const renderRow = (cells, tag) =>
        `<tr>${cells.map((cell) => `<${tag}>${renderInlineWithCode(cell)}</${tag}>`).join("")}</tr>`;
      htmlParts.push(
        `<table><thead>${renderRow(headerCells, "th")}</thead><tbody>${bodyRows.map((row) => renderRow(row, "td")).join("")}</tbody></table>`,
      );
      continue;
    }

    const listMatch = matchListItem(line);
    if (listMatch) {
      const isOrdered = OL_RE.test(line);
      const baseIndent = listMatch[1].length;
      const listItems = [];
      const isSameListType = (candidateLine) => {
        const candidateMatch = matchListItem(candidateLine);
        return (
          !!candidateMatch &&
          candidateMatch[1].length === baseIndent &&
          OL_RE.test(candidateLine) === isOrdered
        );
      };

      while (lineIndex < lines.length) {
        const itemMatch = matchListItem(lines[lineIndex]);
        if (itemMatch && itemMatch[1].length === baseIndent) {
          if (!isSameListType(lines[lineIndex])) {
            break;
          }
          listItems.push([itemMatch[3]]);
          lineIndex += 1;
          continue;
        }
        if (BLANK_LINE_RE.test(lines[lineIndex])) {
          if (lineIndex + 1 >= lines.length || BLANK_LINE_RE.test(lines[lineIndex + 1])) {
            break;
          }
          const nextMatch = matchListItem(lines[lineIndex + 1]);
          if (
            (!nextMatch && lines[lineIndex + 1].search(/\S/) <= baseIndent) ||
            (nextMatch && nextMatch[1].length === baseIndent && !isSameListType(lines[lineIndex + 1]))
          ) {
            break;
          }
          listItems[listItems.length - 1].push("");
          lineIndex += 1;
          continue;
        }
        if (!listItems.length || lines[lineIndex].search(/\S/) <= baseIndent) {
          break;
        }
        listItems[listItems.length - 1].push(lines[lineIndex].slice(baseIndent + 2));
        lineIndex += 1;
      }

      const listTag = isOrdered ? "ol" : "ul";
      const startAttr =
        isOrdered && listMatch[2] !== "1" ? ` start="${Number(listMatch[2])}"` : "";
      const renderedItems = listItems.map((itemLines) => {
        const innerHtml = renderMarkdownBlocks(itemLines);
        const unwrapped =
          innerHtml.startsWith("<p>") && !innerHtml.includes("<p>", 1)
            ? innerHtml.replace("<p>", "").replace("</p>", "")
            : innerHtml;
        return `<li>${unwrapped}</li>`;
      });
      htmlParts.push(`<${listTag}${startAttr}>${renderedItems.join("")}</${listTag}>`);
      continue;
    }

    const paragraphLines = [];
    while (
      lineIndex < lines.length &&
      !BLANK_LINE_RE.test(lines[lineIndex]) &&
      !FENCE_RE.test(lines[lineIndex]) &&
      !HEADING_RE.test(lines[lineIndex]) &&
      !HR_RE.test(lines[lineIndex]) &&
      !BLOCKQUOTE_RE.test(lines[lineIndex]) &&
      !matchListItem(lines[lineIndex])
    ) {
      paragraphLines.push(lines[lineIndex].replace(/^\s+/, ""));
      lineIndex += 1;
    }
    htmlParts.push(
      `<p>${renderInlineWithCode(paragraphLines.join("\n")).replace(/ {2}\n/g, "<br>")}</p>`,
    );
  }

  return htmlParts.join("");
}

function renderMarkdown(source) {
  return renderMarkdownBlocks(source.replace(/\r\n?/g, "\n").split("\n"));
}

function splitMarkdownSegments(source) {
  const lines = source.replace(/\r\n?/g, "\n").split("\n");
  const segments = [];
  let proseLines = [];

  const flushProse = () => {
    const text = proseLines.join("\n");
    if (text.trim()) {
      segments.push({
        code: false,
        lang: "",
        text,
      });
    }
    proseLines = [];
  };

  let lineIndex = 0;
  while (lineIndex < lines.length) {
    const fenceMatch = FENCE_RE.exec(lines[lineIndex]);
    if (!fenceMatch) {
      proseLines.push(lines[lineIndex]);
      lineIndex += 1;
      continue;
    }
    flushProse();
    const fenceChar = fenceMatch[1][0];
    const codeLines = [];
    lineIndex += 1;
    while (
      lineIndex < lines.length &&
      !new RegExp(`^\\s{0,3}${fenceChar}{3,}\\s*$`).test(lines[lineIndex])
    ) {
      codeLines.push(lines[lineIndex]);
      lineIndex += 1;
    }
    lineIndex += 1;
    segments.push({
      code: true,
      lang: fenceMatch[2] ?? "",
      text: codeLines.join("\n"),
    });
  }

  flushProse();
  return segments;
}

export { escapeHtml, renderMarkdown, splitMarkdownSegments };
