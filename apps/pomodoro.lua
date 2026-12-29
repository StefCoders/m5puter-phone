-- Pomodoro timer. 25 min focus / 5 min break. Enter start/pause, R reset, S skip.
-- author: m5puter
local WORK, BREAK = 25 * 60, 5 * 60
local phase, left, running, last, done = "work", WORK, false, 0, 0

local function setPhase(p) phase = p; left = (p == "work") and WORK or BREAK end

function on_open() phase, left, running, done = "work", WORK, false, 0 end

function on_key(k)
  if k == "back" then m5.exit(); return true end
  if k == "enter" then running = not running; last = m5.millis(); return true end
  if k == "r" or k == "R" then setPhase("work"); running = false; done = 0; return true end
  if k == "s" or k == "S" then setPhase(phase == "work" and "break" or "work"); running = false; return true end
  return true
end

function on_tick()
  m5.animate(running)
  if not running then return end
  local now = m5.millis()
  if now - last >= 1000 then
    left = left - (now - last) // 1000
    last = now
    if left <= 0 then
      if phase == "work" then done = done + 1; setPhase("break"); m5.toast("Pomodoro done \xE2\x80\x94 take a break")
      else setPhase("work"); m5.toast("Break over \xE2\x80\x94 back to focus") end
      running = false
    end
  end
end

function draw()
  screen.fill(screen.BG)
  local c = phase == "work" and screen.ACCENT or screen.GOOD
  screen.textc(screen.W // 2, screen.TOP + 4, phase == "work" and "FOCUS" or "BREAK", c, screen.SMALL)
  local t = string.format("%d:%02d", left // 60, left % 60)
  screen.text((screen.W - screen.width(t, screen.HUGE)) // 2, screen.TOP + 26, t, screen.TEXT, screen.HUGE)
  screen.textc(screen.W // 2, screen.TOP + 82, running and "Enter to pause" or "Enter to start", screen.MUTED, screen.BODY)
  screen.textc(screen.W // 2, screen.H - 24, "completed today: " .. done, screen.FAINT, screen.SMALL)
  screen.text(10, screen.H - 12, "Enter  \xC2\xB7  R reset  \xC2\xB7  S skip", screen.FAINT, screen.SMALL)
end
