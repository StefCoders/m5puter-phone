-- Password generator. Up/Down length, D digits, S symbols, Enter regenerates.
-- author: m5puter
local length, useSym, useDig, pw = 16, true, true, ""
local lower = "abcdefghijklmnopqrstuvwxyz"
local upper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
local digs = "0123456789"
local syms = "!@#$%^&*-_=+?"

local function gen()
  local set = lower .. upper
  if useDig then set = set .. digs end
  if useSym then set = set .. syms end
  local t = {}
  for i = 1, length do local n = math.random(1, #set); t[i] = set:sub(n, n) end
  pw = table.concat(t)
end

function on_open()
  math.randomseed(m5.millis() * 7 + m5.epoch())
  gen()
end

function on_key(k)
  if k == "back" then m5.exit(); return true end
  if k == "enter" then gen(); return true end
  if k == "up" then length = math.min(32, length + 1); gen(); return true end
  if k == "down" then length = math.max(4, length - 1); gen(); return true end
  if k == "d" or k == "D" then useDig = not useDig; gen(); return true end
  if k == "s" or k == "S" then useSym = not useSym; gen(); return true end
  return true
end

function draw()
  screen.fill(screen.BG)
  screen.text(10, screen.TOP + 6, "Password   " .. length .. " chars", screen.FAINT, screen.SMALL)
  screen.rrect(8, screen.TOP + 22, screen.W - 16, 48, 8, screen.SURFACE)
  local half = math.ceil(#pw / 2)
  screen.text(16, screen.TOP + 29, pw:sub(1, half), screen.TEXT, screen.BODY)
  screen.text(16, screen.TOP + 48, pw:sub(half + 1), screen.TEXT, screen.BODY)
  screen.text(10, screen.TOP + 78, (useDig and "digits " or "") .. (useSym and "symbols" or ""), screen.ACCENT, screen.SMALL)
  screen.text(10, screen.H - 12, "Up/Dn len  \xC2\xB7  D digits  \xC2\xB7  S symbols  \xC2\xB7  Enter", screen.FAINT, screen.SMALL)
end
