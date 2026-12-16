/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/editor/languages.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part1:94..108]
// Luau & MoonScript Monarch tokenizers and language configurations

const LUAU_LANG = "luau";
const LUAU_KEYWORDS = [
  "and",
  "break",
  "const",
  "continue",
  "do",
  "else",
  "elseif",
  "end",
  "export",
  "false",
  "for",
  "function",
  "if",
  "in",
  "local",
  "nil",
  "not",
  "or",
  "repeat",
  "return",
  "then",
  "true",
  "type",
  "until",
  "while",
];
const LUAU_BUILTINS = [
  "assert",
  "bit32",
  "buffer",
  "coroutine",
  "debug",
  "error",
  "getfenv",
  "getmetatable",
  "ipairs",
  "math",
  "next",
  "os",
  "pairs",
  "pcall",
  "print",
  "rawequal",
  "rawget",
  "rawlen",
  "rawset",
  "require",
  "select",
  "setmetatable",
  "string",
  "table",
  "task",
  "tonumber",
  "tostring",
  "typeof",
  "unpack",
  "utf8",
  "warn",
  "xpcall",
  "game",
  "workspace",
  "script",
  "shared",
  "Enum",
  "Instance",
  "CFrame",
  "Color3",
  "UDim",
  "UDim2",
  "Vector2",
  "Vector3",
];
const LUAU_MONARCH = {
  defaultToken: "",
  tokenPostfix: ".luau",
  keywords: LUAU_KEYWORDS,
  builtins: LUAU_BUILTINS,
  brackets: [
    {
      token: "delimiter.curly",
      open: "{",
      close: "}",
    },
    {
      token: "delimiter.square",
      open: "[",
      close: "]",
    },
    {
      token: "delimiter.parenthesis",
      open: "(",
      close: ")",
    },
  ],
  operators: [
    "+",
    "-",
    "*",
    "/",
    "//",
    "%",
    "^",
    "#",
    "==",
    "~=",
    "<=",
    ">=",
    "<",
    ">",
    "=",
    "..",
    "...",
    "+=",
    "-=",
    "*=",
    "/=",
    "%=",
    "^=",
    "..=",
    "::",
    "->",
    "?",
    "|",
    "&",
  ],
  symbols: /[=><!~?:&|+\-*/^%#.]+/,
  escapes: /\\(?:[abfnrtvz\\"'`\n]|x[0-9A-Fa-f]{2}|z\s*|\d{1,3}|u\{[0-9A-Fa-f]+\})/,
  tokenizer: {
    root: [
      [
        /[a-zA-Z_]\w*(?=\s*[({"'`])/,
        {
          cases: {
            "@keywords": "keyword",
            "@default": "function",
          },
        },
      ],
      [
        /[a-zA-Z_]\w*/,
        {
          cases: {
            "@keywords": "keyword",
            "@builtins": "type.identifier",
            "@default": "identifier",
          },
        },
      ],
      {
        include: "@whitespace",
      },
      [/[{}()[\]]/, "@brackets"],
      [
        /@symbols/,
        {
          cases: {
            "@operators": "operator",
            "@default": "",
          },
        },
      ],
      [/\d+(?:\.\d*)?[eE][-+]?\d+/, "number.float"],
      [/\d*\.\d+/, "number.float"],
      [/0[xX][0-9a-fA-F_]+/, "number.hex"],
      [/0[bB][01_]+/, "number.binary"],
      [/[\d_]+/, "number"],
      [/[;,]/, "delimiter"],
      [/"/, "string", '@string."'],
      [/'/, "string", "@string.'"],
      [/`/, "string", "@interpolated"],
      [
        /\[(=*)\[/,
        {
          token: "string",
          next: "@longstring.$1",
        },
      ],
    ],
    whitespace: [
      [/[ \t\r\n]+/, ""],
      [
        /--\[(=*)\[/,
        {
          token: "comment",
          next: "@longcomment.$1",
        },
      ],
      [/--.*$/, "comment"],
    ],
    string: [
      [/[^\\"'`]+/, "string"],
      [/@escapes/, "string.escape"],
      [/\\./, "string.escape.invalid"],
      [
        /["'`]/,
        {
          cases: {
            "$#==$S2": {
              token: "string",
              next: "@pop",
            },
            "@default": "string",
          },
        },
      ],
    ],
    interpolated: [
      [/[^\\`{]+/, "string"],
      [/@escapes/, "string.escape"],
      [
        /\{/,
        {
          token: "delimiter.curly",
          next: "@interpolation",
        },
      ],
      [/`/, "string", "@pop"],
    ],
    interpolation: [
      [
        /\}/,
        {
          token: "delimiter.curly",
          next: "@pop",
        },
      ],
      {
        include: "@root",
      },
    ],
    longstring: [
      [/[^\]]+/, "string"],
      [
        /\](=*)\]/,
        {
          cases: {
            "$1==$S2": {
              token: "string",
              next: "@pop",
            },
            "@default": "string",
          },
        },
      ],
      [/./, "string"],
    ],
    longcomment: [
      [/[^\]]+/, "comment"],
      [
        /\](=*)\]/,
        {
          cases: {
            "$1==$S2": {
              token: "comment",
              next: "@pop",
            },
            "@default": "comment",
          },
        },
      ],
      [/./, "comment"],
    ],
  },
};
const LUAU_CONFIG = {
  comments: {
    lineComment: "--",
    blockComment: ["--[[", "]]"],
  },
  brackets: [
    ["{", "}"],
    ["[", "]"],
    ["(", ")"],
  ],
  autoClosingPairs: [
    {
      open: "{",
      close: "}",
    },
    {
      open: "[",
      close: "]",
    },
    {
      open: "(",
      close: ")",
    },
    {
      open: '"',
      close: '"',
      notIn: ["string"],
    },
    {
      open: "'",
      close: "'",
      notIn: ["string"],
    },
    {
      open: "`",
      close: "`",
      notIn: ["string"],
    },
  ],
  surroundingPairs: [
    {
      open: "{",
      close: "}",
    },
    {
      open: "[",
      close: "]",
    },
    {
      open: "(",
      close: ")",
    },
    {
      open: '"',
      close: '"',
    },
    {
      open: "'",
      close: "'",
    },
    {
      open: "`",
      close: "`",
    },
  ],
  indentationRules: {
    increaseIndentPattern:
      /^\s*(?:if\b.*\bthen|else\b|elseif\b.*\bthen|for\b.*\bdo|while\b.*\bdo|do\b|repeat\b|(?:local\s+)?function\b.*[({]?\s*)$|[{([]\s*$/,
    decreaseIndentPattern: /^\s*(?:end\b|else\b|elseif\b|until\b|[})\]])/,
  },
};
const MOONSCRIPT_LANG = "moonscript";
const MOONSCRIPT_KEYWORDS = [
  "and",
  "break",
  "class",
  "continue",
  "do",
  "else",
  "elseif",
  "export",
  "extends",
  "false",
  "for",
  "from",
  "if",
  "import",
  "in",
  "local",
  "new",
  "nil",
  "not",
  "or",
  "repeat",
  "return",
  "self",
  "super",
  "switch",
  "then",
  "true",
  "unless",
  "until",
  "using",
  "when",
  "while",
  "with",
];
const MOONSCRIPT_BUILTINS = [
  "assert",
  "error",
  "ipairs",
  "next",
  "pairs",
  "pcall",
  "print",
  "rawequal",
  "rawget",
  "rawset",
  "select",
  "setmetatable",
  "getmetatable",
  "tonumber",
  "tostring",
  "type",
  "unpack",
  "xpcall",
  "coroutine",
  "string",
  "table",
  "math",
  "os",
  "io",
  "game",
  "workspace",
  "script",
  "shared",
];
const MOONSCRIPT_MONARCH = {
  defaultToken: "",
  tokenPostfix: ".moon",
  keywords: MOONSCRIPT_KEYWORDS,
  builtins: MOONSCRIPT_BUILTINS,
  brackets: [
    {
      token: "delimiter.curly",
      open: "{",
      close: "}",
    },
    {
      token: "delimiter.square",
      open: "[",
      close: "]",
    },
    {
      token: "delimiter.parenthesis",
      open: "(",
      close: ")",
    },
  ],
  operators: [
    "+",
    "-",
    "*",
    "/",
    "//",
    "%",
    "^",
    "#",
    "==",
    "!=",
    "~=",
    "<=",
    ">=",
    "<",
    ">",
    "=",
    "..",
    "...",
    "+=",
    "-=",
    "*=",
    "/=",
    "%=",
    "..=",
    "or=",
    "and=",
    "->",
    "=>",
    "\\",
    "!",
    "@@",
    "@",
    "::",
  ],
  symbols: /[=><!~?:&|+\-*/^%#.\\@]+/,
  escapes: /\\(?:[abfnrtvz\\"'`\n]|x[0-9A-Fa-f]{2}|z\s*|\d{1,3}|u\{[0-9A-Fa-f]+\})/,
  tokenizer: {
    root: [
      [/[A-Z]\w*/, "type.identifier"],
      [
        /[a-zA-Z_]\w*(?=\s*[({"'`!])/,
        {
          cases: {
            "@keywords": "keyword",
            "@default": "function",
          },
        },
      ],
      [
        /[a-zA-Z_]\w*/,
        {
          cases: {
            "@keywords": "keyword",
            "@builtins": "type.identifier",
            "@default": "identifier",
          },
        },
      ],
      {
        include: "@whitespace",
      },
      [/[{}()[\]]/, "@brackets"],
      [
        /@symbols/,
        {
          cases: {
            "@operators": "operator",
            "@default": "",
          },
        },
      ],
      [/\d+(?:\.\d*)?[eE][-+]?\d+/, "number.float"],
      [/\d*\.\d+/, "number.float"],
      [/0[xX][0-9a-fA-F_]+/, "number.hex"],
      [/[\d_]+/, "number"],
      [/[;,]/, "delimiter"],
      [/"/, "string", '@string."'],
      [/'/, "string", "@string.'"],
      [
        /\[(=*)\[/,
        {
          token: "string",
          next: "@longstring.$1",
        },
      ],
    ],
    whitespace: [
      [/[ \t\r\n]+/, ""],
      [
        /--\[(=*)\[/,
        {
          token: "comment",
          next: "@longcomment.$1",
        },
      ],
      [/--.*$/, "comment"],
    ],
    string: [
      [/[^\\"'#]+/, "string"],
      [
        /#\{/,
        {
          token: "delimiter.curly",
          next: "@interpolation",
        },
      ],
      [/@escapes/, "string.escape"],
      [/\\./, "string.escape.invalid"],
      [
        /["']/,
        {
          cases: {
            "$#==$S2": {
              token: "string",
              next: "@pop",
            },
            "@default": "string",
          },
        },
      ],
    ],
    interpolation: [
      [
        /\}/,
        {
          token: "delimiter.curly",
          next: "@pop",
        },
      ],
      {
        include: "@root",
      },
    ],
    longstring: [
      [/[^\]]+/, "string"],
      [
        /\](=*)\]/,
        {
          cases: {
            "$1==$S2": {
              token: "string",
              next: "@pop",
            },
            "@default": "string",
          },
        },
      ],
      [/./, "string"],
    ],
    longcomment: [
      [/[^\]]+/, "comment"],
      [
        /\](=*)\]/,
        {
          cases: {
            "$1==$S2": {
              token: "comment",
              next: "@pop",
            },
            "@default": "comment",
          },
        },
      ],
      [/./, "comment"],
    ],
  },
};
const MOONSCRIPT_CONFIG = {
  comments: {
    lineComment: "--",
    blockComment: ["--[[", "]]"],
  },
  brackets: [
    ["{", "}"],
    ["[", "]"],
    ["(", ")"],
  ],
  autoClosingPairs: [
    {
      open: "{",
      close: "}",
    },
    {
      open: "[",
      close: "]",
    },
    {
      open: "(",
      close: ")",
    },
    {
      open: '"',
      close: '"',
      notIn: ["string"],
    },
    {
      open: "'",
      close: "'",
      notIn: ["string"],
    },
  ],
  surroundingPairs: [
    {
      open: "{",
      close: "}",
    },
    {
      open: "[",
      close: "]",
    },
    {
      open: "(",
      close: ")",
    },
    {
      open: '"',
      close: '"',
    },
    {
      open: "'",
      close: "'",
    },
  ],
  indentationRules: {
    increaseIndentPattern: /(->|=>|:|\bthen\b|\bdo\b|\belse\b)\s*$/,
    decreaseIndentPattern: /^\s*(else|elseif|when)\b/,
  },
};
const MARKDOWN_LANG = "markdown";

function fileExtension(tab) {
  const fileName = tab.path ?? tab.title;
  const dotIndex = fileName.lastIndexOf(".");
  return dotIndex > 0 ? fileName.slice(dotIndex).toLowerCase() : "";
}

function isMoonscriptTab(tab) {
  return fileExtension(tab) === ".moon";
}

function isMarkdownTab(tab) {
  const ext = fileExtension(tab);
  return ext === ".md" || ext === ".markdown";
}

function tabLanguage(tab) {
  return isMoonscriptTab(tab) ? MOONSCRIPT_LANG : isMarkdownTab(tab) ? MARKDOWN_LANG : LUAU_LANG;
}

export {
  LUAU_LANG,
  LUAU_KEYWORDS,
  LUAU_BUILTINS,
  LUAU_MONARCH,
  LUAU_CONFIG,
  MOONSCRIPT_LANG,
  MOONSCRIPT_KEYWORDS,
  MOONSCRIPT_BUILTINS,
  MOONSCRIPT_MONARCH,
  MOONSCRIPT_CONFIG,
  MARKDOWN_LANG,
  isMoonscriptTab,
  isMarkdownTab,
  tabLanguage,
};
