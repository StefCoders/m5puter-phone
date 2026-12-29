-- Unit converter. Type a number; Up/Down pick the conversion.
-- author: m5puter
local convs = {
  { "km", "mi", 0.621371 }, { "mi", "km", 1.609344 },
  { "m", "ft", 3.280840 }, { "ft", "m", 0.304800 },
  { "cm", "in", 0.393701 }, { "in", "cm", 2.540000 },
  { "kg", "lb", 2.204623 }, { "lb", "kg", 0.453592 },
  { "C", "F", nil }, { "F", "C", nil },
  { "L", "gal", 0.264172 }, { "gal", "L", 3.785412 },
}
local sel, input = 1, ""

local function convert()
  local n = tonumber(input)
  if not n then return nil end
  local c = convs[sel]
  if c[1] == "C" then return n * 9 / 5 + 32 end
  if c[1] == "F" then return (n - 32) * 5 / 9 end
  return n * c[3]
end

function on_open() sel, input = 1, "" end

function on_key(k)
  if k == "back" then
    if input ~= "" then input = input:sub(1, -2) else m5.exit() end
    return true
  end
  if k == "up" then sel = sel > 1 and sel - 1 or #convs; return true end
  if k == "down" then sel = sel < #convs and sel + 1 or 1; return true end
  if k == "c" or k == "C" then input = ""; return true end
  if k:match("^[0-9%.%-]$") then input = input .. k; return true end
  return true
end

function draw()
  screen.fill(screen.BG)
  local c = convs[sel]
  screen.text(10, screen.TOP + 6, "Convert   " .. c[1] .. " \xE2\x86\x92 " .. c[2], screen.FAINT, screen.SMALL)
  screen.rrect(8, screen.TOP + 22, screen.W - 16, 34, 8, screen.SURFACE)
  screen.text(16, screen.TOP + 30, (input == "" and "0" or input) .. "  " .. c[1], screen.TEXT, screen.BODY)
  local r = convert()
  local out = r and (string.format("%.5g", r) .. "  " .. c[2]) or "\xE2\x80\x94"
  screen.text(16, screen.TOP + 66, out, screen.ACCENT, screen.BOLD)
  screen.text(10, screen.H - 12, "Up/Down unit  \xC2\xB7  type value  \xC2\xB7  Del back", screen.FAINT, screen.SMALL)
end
