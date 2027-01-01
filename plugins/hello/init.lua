-- Example Blouse plugin. Runs in a sandboxed Lua 5.1 VM on its own worker
-- thread; it interacts with the browser only through the `blouse` table.

local last_url = "none"

blouse.command("hello", "on_hello", "Say hello (args are echoed; try: hello open)")
blouse.keymap("normal", "gh", "hello keymap")
blouse.on("load-finished", "on_load")

function on_load(url)
  last_url = url
end

function on_hello(args, count)
  local times = count or 0
  if times == 0 then times = 1 end
  local who = args
  if who == nil or who == "" then who = "world" end
  blouse.status("hello " .. who .. " x" .. times .. " (last load: " .. last_url .. ")", "accent")
  if who == "open" then
    blouse.open("about:blank")
  end
  if who == "tab" then
    blouse.tab_open("about:blank")
  end
end
