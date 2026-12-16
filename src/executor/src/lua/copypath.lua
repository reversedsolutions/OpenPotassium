-- [OpenPotassium] Explorer CopyPath payload
-- Source SHA-256 : 2c1b515fb7ca6920c5c7f43a5fd291a032539fb03bb4e2063e0d9a3998b5cd2d
-- Origin VA      : @0x18008f4e0..0x18008fff0 (SSE2 xorstr_ embedded Explorer CopyPath Lua payload)
-- Confidence     : ALTA (behaviour-preserving readable rewrite of the recovered payload)
-- Pending Blocks : 0
-- License        : MIT (same as the OpenPotassium project; this is a clean-room rewrite)

local args = ...
local instance = args.instance
local isService = args.func
local emitPath = args.func2

-- Map a byte to its Lua double-quoted-string escape. Printable ASCII other than
-- '"' and '\' is kept as-is; control bytes (0..31) and high bytes (127..255)
-- become three-digit decimal escapes.
local byteEscapes = {
    ['"'] = '\\"',
    ["\\"] = "\\\\",
}
for code = 0, 31 do
    byteEscapes[string.char(code)] = string.format("\\%03d", code)
end
for code = 127, 255 do
    byteEscapes[string.char(code)] = string.format("\\%03d", code)
end

local function escapeName(name)
    return (string.gsub(name, ".", function(ch)
        return byteEscapes[ch] or ch
    end))
end

local path = ""
local current = instance
while current do
    if current == game then
        path = "game" .. path
        break
    end

    local className = current.ClassName
    local name = tostring(current)
    local segment
    if string.match(name, "^[%a_][%w_]*$") then
        segment = "." .. name
    else
        segment = '["' .. escapeName(name) .. '"]'
    end

    local parent = current.Parent
    if parent then
        local firstWithName = parent:FindFirstChild(name)
        if firstWithName and firstWithName ~= current then
            local siblings = parent:GetChildren()
            segment = ":GetChildren()[" .. table.find(siblings, current) .. "]"
        elseif parent == game and isService(current) then
            segment = ':GetService("' .. className .. '")'
        end
    end

    path = segment .. path
    current = parent
end

emitPath(path)
