-- Magic 8-ball. Think of a question, press Enter.
-- author: m5puter
local ans = { "It is certain", "Without a doubt", "Yes, definitely", "Most likely", "Signs say yes", "Try again later", "Ask again", "Cannot predict", "Don't count on it", "My reply is no", "Very doubtful", "Outlook not good" }
local cur, shake
function on_open() cur = "Ask a question"; shake = 0 end
function on_key(k)
  if k == "enter" or k == " " then shake = 12; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick() if shake > 0 then m5.animate(true); shake = shake - 1; if shake == 0 then cur = ans[math.random(#ans)] end end end
function draw()
  screen.fill(screen.BG)
  local dx = shake > 0 and math.random(-3, 3) or 0
  local cx, cy = screen.W / 2 + dx, 48
  screen.circle(cx, cy, 32, screen.rgb(28, 28, 38))
  screen.circle(cx, cy, 15, screen.ACCENT)
  screen.textc(cx, cy - 9, "8", screen.TEXT, screen.BOLD)
  screen.textc(screen.W / 2, 98, shake > 0 and "..." or cur, screen.TEXT, screen.BODY)
end
