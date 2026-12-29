-- Calculator. Type an expression; Enter or = evaluates, Del clears/exits, C resets.
-- author: m5puter
local expr, result, err = "", "", false

local function evaluate()
  if expr == "" then return end
  -- only arithmetic characters are ever appended, so this is safe to load
  local f = load("return " .. expr)
  if not f then result = "error"; err = true; return end
  local ok, v = pcall(f)
  if not ok or type(v) ~= "number" then result = "error"; err = true; return end
  err = false
  if v == math.floor(v) and math.abs(v) < 1e15 then
    result = string.format("%d", v)
  else
    result = string.format("%.6g", v)
  end
end

function on_open() expr, result, err = "", "", false end

function on_key(k)
  if k == "back" then
    if expr ~= "" then expr = expr:sub(1, -2); result = ""; err = false
    else m5.exit() end
    return true
  end
  if k == "enter" or k == "=" then evaluate(); return true end
  if k == "c" or k == "C" then expr, result, err = "", "", false; return true end
  if k:match("^[0-9%.%+%-%*/%(%)%% ]$") then
    if result ~= "" and not err and expr ~= "" and k:match("^[0-9%.]$") then expr = "" end
    expr = expr .. k
    result = ""
    return true
  end
  return true
end

function draw()
  screen.fill(screen.BG)
  screen.text(10, screen.TOP + 6, "Calculator", screen.FAINT, screen.SMALL)
  screen.rrect(8, screen.TOP + 22, screen.W - 16, 40, 8, screen.SURFACE)
  local shown = expr == "" and "0" or expr
  if screen.width(shown, screen.BODY) > screen.W - 28 then
    shown = "…" .. shown:sub(-18)
  end
  screen.text(16, screen.TOP + 30, shown, screen.TEXT, screen.BODY)
  if result ~= "" then
    screen.text(screen.W - 16 - screen.width(result, screen.BOLD), screen.TOP + 72,
      result, err and screen.BAD or screen.ACCENT, screen.BOLD)
  end
  screen.text(10, screen.H - 12, "Enter =  ·  Del back  ·  C clear", screen.FAINT, screen.SMALL)
end
