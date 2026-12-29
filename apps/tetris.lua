-- Tetris. Left/Right move, Up rotate, Down soft-drop, Space hard-drop.
-- Enter restarts after a game over. author: m5puter
local COLS, ROWS, cell = 10, 18, 7
local ox, oy
local shapes = {
  { c = 1, rot = true,  cells = { { -1, 0 }, { 0, 0 }, { 1, 0 }, { 2, 0 } } }, -- I
  { c = 2, rot = false, cells = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } },  -- O
  { c = 3, rot = true,  cells = { { -1, 0 }, { 0, 0 }, { 1, 0 }, { 0, 1 } } }, -- T
  { c = 4, rot = true,  cells = { { 0, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 } } }, -- S
  { c = 5, rot = true,  cells = { { -1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 } } }, -- Z
  { c = 6, rot = true,  cells = { { -1, 0 }, { 0, 0 }, { 1, 0 }, { 1, 1 } } }, -- J
  { c = 7, rot = true,  cells = { { -1, 0 }, { 0, 0 }, { 1, 0 }, { -1, 1 } } }, -- L
}
local board, cur, px, py, score, over, last, speed, pal

local function pcolor(i)
  if not pal then
    pal = { screen.rgb(45, 212, 191), screen.rgb(250, 204, 21), screen.rgb(192, 132, 252),
      screen.rgb(74, 222, 128), screen.rgb(248, 113, 113), screen.rgb(96, 165, 250), screen.rgb(251, 146, 60) }
  end
  return pal[i] or screen.TEXT
end

local function newBoard()
  board = {}
  for y = 1, ROWS do board[y] = {}; for x = 1, COLS do board[y][x] = 0 end end
end

local function collide(cells, atx, aty)
  for _, c in ipairs(cells) do
    local x, y = atx + c[1], aty + c[2]
    if x < 1 or x > COLS or y > ROWS then return true end
    if y >= 1 and board[y][x] ~= 0 then return true end
  end
  return false
end

local function spawn()
  local s = shapes[math.random(1, #shapes)]
  cur = { c = s.c, rot = s.rot, cells = {} }
  for i, cc in ipairs(s.cells) do cur.cells[i] = { cc[1], cc[2] } end
  px, py = COLS // 2, 1
  if collide(cur.cells, px, py) then over = true end
end

local function lock()
  for _, c in ipairs(cur.cells) do
    local x, y = px + c[1], py + c[2]
    if y >= 1 then board[y][x] = cur.c end
  end
  local cleared, y = 0, ROWS
  while y >= 1 do
    local full = true
    for x = 1, COLS do if board[y][x] == 0 then full = false; break end end
    if full then
      cleared = cleared + 1
      for yy = y, 2, -1 do for x = 1, COLS do board[yy][x] = board[yy - 1][x] end end
      for x = 1, COLS do board[1][x] = 0 end
    else
      y = y - 1
    end
  end
  if cleared > 0 then
    score = score + ({ 100, 300, 500, 800 })[cleared]
    if speed > 120 then speed = speed - cleared * 8 end
  end
  spawn()
end

local function tryMove(dx, dy)
  if collide(cur.cells, px + dx, py + dy) then return false end
  px, py = px + dx, py + dy
  return true
end

local function rotate()
  if not cur.rot then return end
  local nc = {}
  for i, c in ipairs(cur.cells) do nc[i] = { -c[2], c[1] } end
  if not collide(nc, px, py) then cur.cells = nc
  elseif not collide(nc, px - 1, py) then cur.cells = nc; px = px - 1
  elseif not collide(nc, px + 1, py) then cur.cells = nc; px = px + 1 end
end

local function start()
  ox = (screen.W - COLS * cell) // 2
  oy = screen.TOP + 1
  newBoard(); score = 0; over = false; speed = 500; last = m5.millis()
  spawn()
end

function on_open() math.randomseed(m5.millis()); start() end

function on_key(k)
  if k == "back" then m5.exit(); return true end
  if over then if k == "enter" then start() end; return true end
  if k == "left" then tryMove(-1, 0); return true end
  if k == "right" then tryMove(1, 0); return true end
  if k == "up" then rotate(); return true end
  if k == "down" then tryMove(0, 1); last = m5.millis(); return true end
  if k == " " then while tryMove(0, 1) do end; lock(); return true end
  return true
end

function on_tick()
  m5.animate(not over)
  if over then return end
  local now = m5.millis()
  if now - last >= speed then
    last = now
    if not tryMove(0, 1) then lock() end
  end
end

local function cellRect(x, y, col)
  screen.rect(ox + (x - 1) * cell, oy + (y - 1) * cell, cell - 1, cell - 1, col)
end

function draw()
  screen.fill(screen.BG)
  screen.rect(ox - 2, oy - 1, COLS * cell + 3, ROWS * cell + 1, screen.SURFACE)
  screen.rect(ox - 1, oy, COLS * cell + 1, ROWS * cell - 1, screen.BG)
  for y = 1, ROWS do for x = 1, COLS do if board[y][x] ~= 0 then cellRect(x, y, pcolor(board[y][x])) end end end
  if not over then
    for _, c in ipairs(cur.cells) do
      local x, y = px + c[1], py + c[2]
      if y >= 1 then cellRect(x, y, pcolor(cur.c)) end
    end
  end
  local rx = ox + COLS * cell + 8
  screen.text(rx, screen.TOP + 6, "SCORE", screen.FAINT, screen.SMALL)
  screen.text(rx, screen.TOP + 18, tostring(score), screen.TEXT, screen.BOLD)
  if over then
    screen.text(rx, screen.TOP + 54, "GAME", screen.BAD, screen.SMALL)
    screen.text(rx, screen.TOP + 66, "OVER", screen.BAD, screen.SMALL)
    screen.text(rx, screen.TOP + 84, "Enter", screen.MUTED, screen.SMALL)
  else
    screen.text(rx, screen.H - 40, "\xE2\x86\x90\xE2\x86\x92 move", screen.FAINT, screen.SMALL)
    screen.text(rx, screen.H - 28, "\xE2\x86\x91 spin", screen.FAINT, screen.SMALL)
    screen.text(rx, screen.H - 16, "Spc drop", screen.FAINT, screen.SMALL)
  end
end
