-- Renders each case: one track, the test file, Pulse73EQ with the case's knob settings.
local log = io.open(OUTDIR .. "/log.txt", "w")
local function L(s) log:write(s .. "\n"); log:flush() end

local function setup_render(sr, name)
  reaper.GetSetProjectInfo(0, "PROJECT_SRATE", sr, true)
  reaper.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true)
  reaper.GetSetProjectInfo(0, "RENDER_SETTINGS", 0, true)    -- master mix
  reaper.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 1, true)  -- entire project
  reaper.GetSetProjectInfo(0, "RENDER_CHANNELS", 2, true)
  reaper.GetSetProjectInfo(0, "RENDER_SRATE", sr, true)
  reaper.GetSetProjectInfo(0, "RENDER_TAILFLAG", 0, true)
  reaper.GetSetProjectInfo(0, "RENDER_DITHER", 0, true)
  reaper.GetSetProjectInfo_String(0, "RENDER_FILE", OUTDIR, true)
  reaper.GetSetProjectInfo_String(0, "RENDER_PATTERN", name, true)
  reaper.GetSetProjectInfo_String(0, "RENDER_FORMAT", "ZXZhdyAAAA==", true) -- WAV, 32-bit float
end

local function clear_tracks()
  for i = reaper.CountTracks(0) - 1, 0, -1 do reaper.DeleteTrack(reaper.GetTrack(0, i)) end
end

for _, c in ipairs(CASES) do
  local tr, fx
  if c.reopen then
    reaper.Main_openProject("noprompt:" .. c.reopen)
    tr = reaper.GetTrack(0, 0)
    fx = 0
  else
    clear_tracks()
    reaper.GetSetProjectInfo(0, "PROJECT_SRATE", c.sr, true)
    reaper.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true)
    reaper.InsertTrackAtIndex(0, true)
    tr = reaper.GetTrack(0, 0)
    reaper.SetOnlyTrackSelected(tr)
    reaper.SetEditCurPos(0, false, false)
    reaper.InsertMedia(c.inp, 0)
    fx = reaper.TrackFX_AddByName(tr, "VST3:Pulse73EQ", false, -1)
    for idx, v in pairs(c.params) do reaper.TrackFX_SetParamNormalized(tr, fx, idx, v) end
    if c.auto then
      local env = reaper.GetFXEnvelope(tr, fx, 0, true)
      for _, p in ipairs(c.auto) do reaper.InsertEnvelopePoint(env, p[1], p[2], 1, 0, false, true) end
      reaper.Envelope_SortPoints(env)
    end
  end
  setup_render(c.sr, c.name)
  if c.saveproj then reaper.Main_SaveProjectEx(0, c.saveproj, 0) end
  local vals = {}
  for i = 0, 10 do
    local _, fv = reaper.TrackFX_GetFormattedParamValue(tr, fx, i, "")
    vals[#vals + 1] = fv
  end
  local _, pdc = reaper.TrackFX_GetNamedConfigParm(tr, fx, "pdc")
  reaper.Main_OnCommand(42230, 0) -- render using the settings above, auto-close dialog
  L(c.name .. "\tpdc=" .. tostring(pdc) .. "\t" .. table.concat(vals, " | "))
end
L("DONE")
log:close()
reaper.Main_SaveProject(0, false) -- save the open project so REAPER exits without a save prompt
reaper.Main_OnCommand(40004, 0)
