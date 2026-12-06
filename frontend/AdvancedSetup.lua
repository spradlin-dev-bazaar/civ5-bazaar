----------------------------------------------------
-- Bazaar's Plugins screen: the plugins Bazaar found when the mods were switched on, in the order they load.
-- It takes the Advanced Setup slot so it comes first on the way to a game, then opens the screen it replaced.
----------------------------------------------------
include( "InstanceManager" );

local g_InstanceManager = InstanceManager:new( "PluginInstance", "Root", Controls.PluginStack );

local g_NextSetup = nil;

-- Bazaar's own notes, rows with no key, stay at the top and cannot be moved.
local g_Notes = {};
-- The plugins as shown, top first, with the player's moves, skips and settings.
local g_Plugins = {};
-- The order, skips and settings Bazaar last loaded.
local g_Loaded = {};

local function Lines(text)
	local lines = {};
	for line in string.gmatch(text or "", "[^\n]+") do
		table.insert(lines, line);
	end
	return lines;
end

local function HasKey(keys, key)
	for _, k in ipairs(keys) do
		if string.lower(k) == string.lower(key) then
			return true;
		end
	end
	return false;
end

local function SettingsByKey()
	local settings, byName = {}, {};
	for row in DB.Query("SELECT PluginKey, Name, Kind, Label, Help, Value, Start, Lowest, Highest, SwitchedOff FROM BazaarPluginSettings ORDER BY PluginKey, Position") do
		local setting = { Name = row.Name, Kind = row.Kind, Label = row.Label or "", Help = row.Help or "", Value = row.Value or "", Start = row.Start or "",
			Lowest = row.Lowest, Highest = row.Highest, SwitchedOff = row.SwitchedOff or "", Choices = {} };
		settings[row.PluginKey] = settings[row.PluginKey] or {};
		table.insert(settings[row.PluginKey], setting);
		byName[row.PluginKey .. "\t" .. row.Name] = setting;
	end
	for row in DB.Query("SELECT PluginKey, Setting, Name, Label FROM BazaarPluginChoices ORDER BY PluginKey, Setting, Position") do
		local setting = byName[row.PluginKey .. "\t" .. row.Setting];
		if setting then
			table.insert(setting.Choices, { Name = row.Name, Label = row.Label or "" });
		end
	end
	return settings;
end

-- Rows come from WritePluginReport in host/CivHostEngine.cpp; nil means the table is missing or unreadable.
local function PluginRows()
	local rows = nil;
	local ok, err = pcall(function()
		for _ in DB.Query("SELECT name FROM sqlite_master WHERE type = 'table' AND name = 'BazaarPlugins'") do
			rows = {};
		end
		if rows then
			local settings = SettingsByKey();
			for row in DB.Query("SELECT PluginKey, Name, Version, Status, Problems, Failed, Skipped, ConflictsWith, UseBothWith FROM BazaarPlugins ORDER BY Position") do
				table.insert(rows, { Key = row.PluginKey or "", Name = row.Name, Version = row.Version, Status = row.Status, Problems = row.Problems,
					Failed = row.Failed == 1, Skip = row.Skipped == 1, ConflictsWith = Lines(row.ConflictsWith), UseBothWith = Lines(row.UseBothWith),
					Settings = settings[row.PluginKey or ""] or {} });
			end
		end
	end);
	if not ok then
		print("Could not read the BazaarPlugins table: " .. tostring(err));
		return nil;
	end
	return rows;
end

local function StatusText(row)
	local status = row.Status or "";
	local color = row.Failed and "[COLOR_NEGATIVE_TEXT]" or "[COLOR_YELLOW]";
	local lines = { row.Failed and ("[COLOR_NEGATIVE_TEXT]" .. status .. "[ENDCOLOR]") or status };
	for problem in string.gmatch(row.Problems or "", "[^\n]+") do
		table.insert(lines, color .. problem .. "[ENDCOLOR]");
	end
	local switchedOff = 0;
	for _, setting in ipairs(row.Settings) do
		if setting.SwitchedOff ~= "" then
			switchedOff = switchedOff + 1;
		end
	end
	if switchedOff > 0 then
		table.insert(lines, "[COLOR_YELLOW]Bazaar switched off " .. switchedOff .. " of this plugin's settings for this game. Click Settings to see why.[ENDCOLOR]");
	end
	return table.concat(lines, "[NEWLINE]");
end

local function NumberInRange(setting, text)
	if not string.find(text, "^%-?%d+$") then
		return nil;
	end
	return string.format("%d", math.min(math.max(tonumber(text), setting.Lowest), setting.Highest));
end

-- The text in a number's box counts only while it is a whole number, so that clearing the box to type another number
-- leaves the value as it was.
local function ValueOf(setting)
	return (setting.Typed and NumberInRange(setting, setting.Typed)) or setting.Value;
end

local function SettingsText(settings)
	local lines = {};
	for _, setting in ipairs(settings) do
		table.insert(lines, setting.Name .. "=" .. setting.Value);
	end
	return table.concat(lines, "\n");
end

local function Changed()
	if #g_Plugins ~= #g_Loaded then
		return true;
	end
	for i, row in ipairs(g_Plugins) do
		if row.Key ~= g_Loaded[i].Key or row.Skip ~= g_Loaded[i].Skip or table.concat(row.UseBothWith, "\n") ~= g_Loaded[i].UseBothWith
			or SettingsText(row.Settings) ~= g_Loaded[i].Settings then
			return true;
		end
	end
	return false;
end

local function ShowActions()
	Controls.ReloadButton:SetHide(not Changed());
	Controls.ActionStack:CalculateSize();
	Controls.ActionStack:ReprocessAnchoring();
end

local function ShowSetting(stack, setting)
	local s = {};
	ContextPtr:BuildInstanceForControl("SettingInstance", s, stack);
	s.OnOffBox:SetHide(setting.Kind ~= "on-off");
	s.SettingName:SetHide(setting.Kind == "on-off");
	s.NumberBox:SetHide(setting.Kind ~= "number");
	s.ChoicePull:SetHide(setting.Kind ~= "choice");
	if setting.Kind == "on-off" then
		s.OnOffBox:GetTextButton():SetText(setting.Label);
		s.OnOffBox:SetToolTipString(setting.Help);
		s.OnOffBox:SetCheck(setting.Value == "on");
		s.OnOffBox:RegisterCheckHandler(function(checked)
			setting.Value = checked and "on" or "off";
		end);
	elseif setting.Kind == "number" then
		s.SettingName:SetText(setting.Label .. " (" .. setting.Lowest .. " to " .. setting.Highest .. ")");
		s.SettingName:SetToolTipString(setting.Help);
		s.NumberEdit:SetText(ValueOf(setting));
		s.NumberEdit:RegisterCallback(function(_, _, isEnter)
			setting.Typed = s.NumberEdit:GetText();
			if isEnter then
				s.NumberEdit:SetText(ValueOf(setting));
			end
		end);
	else
		s.SettingName:SetText(setting.Label);
		s.SettingName:SetToolTipString(setting.Help);
		local button = s.ChoicePull:GetButton();
		s.ChoicePull:ClearEntries();
		for _, choice in ipairs(setting.Choices) do
			local entry = {};
			s.ChoicePull:BuildEntry("InstanceOne", entry);
			entry.Button:SetText(choice.Label);
			entry.Button:RegisterCallback(Mouse.eLClick, function()
				setting.Value = choice.Name;
				button:SetText(choice.Label);
			end);
			if choice.Name == setting.Value then
				button:SetText(choice.Label);
			end
		end
		s.ChoicePull:CalculateInternals();
	end
	s.SwitchedOff:SetHide(setting.SwitchedOff == "");
	s.SwitchedOff:SetText("[COLOR_YELLOW]Bazaar switched this setting off for this game. " .. setting.SwitchedOff .. "[ENDCOLOR]");
	s.Root:CalculateSize();
end

local function UsesBoth(row)
	for _, key in ipairs(row.ConflictsWith) do
		if not HasKey(row.UseBothWith, key) then
			return false;
		end
	end
	return true;
end

local function PluginRow(key)
	for _, row in ipairs(g_Plugins) do
		if string.lower(row.Key) == string.lower(key) then
			return row;
		end
	end
	return nil;
end

local function SetPair(row, key, useBoth)
	local kept = {};
	for _, k in ipairs(row.UseBothWith) do
		if string.lower(k) ~= string.lower(key) then
			table.insert(kept, k);
		end
	end
	if useBoth then
		table.insert(kept, key);
	end
	row.UseBothWith = kept;
end

-- A choice holds for both plugins, so it is set on both rows; the host would otherwise keep a pair the other row still lists.
local function SetUseBoth(row, useBoth)
	for _, key in ipairs(row.ConflictsWith) do
		SetPair(row, key, useBoth);
		local partner = PluginRow(key);
		if partner then
			SetPair(partner, row.Key, useBoth);
		end
	end
end

local g_Editing = nil;

local function FillSettingsPanel()
	Controls.SettingsStack:DestroyAllChildren();
	for _, setting in ipairs(g_Editing.Row.Settings) do
		ShowSetting(Controls.SettingsStack, setting);
	end
	Controls.SettingsStack:CalculateSize();
	Controls.SettingsStack:ReprocessAnchoring();
	Controls.SettingsScrollPanel:CalculateInternalSize();
end

local function CloseSettingsPanel()
	Controls.SettingsPanel:SetHide(true);
	Controls.SettingsStack:DestroyAllChildren();
	g_Editing = nil;
	ShowActions();
end

-- The panel's functions are global, as the game's own screens' handlers are, so that the in-game checks can call them.
function OpenPluginSettings(key)
	local row = PluginRow(key);
	if row == nil or #row.Settings == 0 then
		return;
	end
	local kept = {};
	for i, setting in ipairs(row.Settings) do
		kept[i] = setting.Value;
	end
	g_Editing = { Row = row, Kept = kept };
	Controls.SettingsTitle:SetText("Settings for " .. (row.Name or ""));
	FillSettingsPanel();
	Controls.SettingsScrollPanel:SetScrollValue(0);
	Controls.SettingsPanel:SetHide(false);
end

function OnSettingsOK()
	for _, setting in ipairs(g_Editing.Row.Settings) do
		setting.Value = ValueOf(setting);
		setting.Typed = nil;
	end
	CloseSettingsPanel();
end
Controls.SettingsOKButton:RegisterCallback( Mouse.eLClick, OnSettingsOK );

function OnSettingsCancel()
	for i, setting in ipairs(g_Editing.Row.Settings) do
		setting.Value = g_Editing.Kept[i];
		setting.Typed = nil;
	end
	CloseSettingsPanel();
end
Controls.SettingsCancelButton:RegisterCallback( Mouse.eLClick, OnSettingsCancel );

function OnStartingValues()
	for _, setting in ipairs(g_Editing.Row.Settings) do
		setting.Value = setting.Start;
		setting.Typed = nil;
	end
	FillSettingsPanel();
end
Controls.StartingValuesButton:RegisterCallback( Mouse.eLClick, OnStartingValues );

local Render;

local function Move(index, step)
	g_Plugins[index], g_Plugins[index + step] = g_Plugins[index + step], g_Plugins[index];
	Render();
end

-- index is the row's place among the plugins, or nil for one of Bazaar's notes.
local function ShowRow(row, isFirst, index)
	local entry = g_InstanceManager:GetInstance();
	entry.Divider:SetHide(isFirst);
	local title = row.Name or "";
	if row.Version and row.Version ~= "" then
		title = title .. " " .. row.Version;
	end
	entry.Title:SetText(title);
	entry.Status:SetText(StatusText(row));
	entry.UseBox:SetHide(index == nil);
	entry.UpButton:SetHide(index == nil);
	entry.DownButton:SetHide(index == nil);
	entry.UseBothRow:SetHide(index == nil or #row.ConflictsWith == 0);
	entry.SettingsButton:SetHide(index == nil or #row.Settings == 0);
	if index then
		entry.SettingsButton:RegisterCallback(Mouse.eLClick, function() OpenPluginSettings(row.Key); end);
		entry.UseBox:SetCheck(not row.Skip);
		entry.UseBox:RegisterCheckHandler(function(checked)
			row.Skip = not checked;
			Render();
		end);
		entry.UseBothBox:SetCheck(UsesBoth(row));
		entry.UseBothBox:RegisterCheckHandler(function(checked)
			SetUseBoth(row, checked);
			Render();
		end);
		entry.UpButton:SetDisabled(index == 1);
		entry.DownButton:SetDisabled(index == #g_Plugins);
		entry.UpButton:RegisterCallback(Mouse.eLClick, function() Move(index, -1); end);
		entry.DownButton:RegisterCallback(Mouse.eLClick, function() Move(index, 1); end);
	end
	entry.Root:CalculateSize();
end

Render = function()
	g_InstanceManager:ResetInstances();
	for i, row in ipairs(g_Notes) do
		ShowRow(row, i == 1, nil);
	end
	for i, row in ipairs(g_Plugins) do
		ShowRow(row, i == 1 and #g_Notes == 0, i);
	end
	ShowActions();
	Controls.PluginStack:CalculateSize();
	Controls.PluginStack:ReprocessAnchoring();
	Controls.PluginScrollPanel:CalculateInternalSize();
end

local function Refresh()
	g_Notes, g_Plugins, g_Loaded = {}, {}, {};
	local rows = PluginRows();
	if rows == nil then
		Controls.EmptyLabel:SetText("Bazaar did not report its plugins, so this list is empty. Details may be in Logs\\Bazaar.log and Logs\\Lua.log.");
	else
		Controls.EmptyLabel:SetText("No plugins are enabled.");
	end
	Controls.EmptyLabel:SetHide(rows ~= nil and #rows > 0);
	for _, row in ipairs(rows or {}) do
		if row.Key == "" then
			table.insert(g_Notes, row);
		else
			table.insert(g_Plugins, row);
			table.insert(g_Loaded, { Key = row.Key, Skip = row.Skip, UseBothWith = table.concat(row.UseBothWith, "\n"), Settings = SettingsText(row.Settings) });
		end
	end
	Render();
end

local function Apply()
	local order = {};
	for i, row in ipairs(g_Plugins) do
		local settings = {};
		for _, setting in ipairs(row.Settings) do
			table.insert(settings, { Name = setting.Name, Value = setting.Value });
		end
		order[i] = { Key = row.Key, Skip = row.Skip, UseBothWith = row.UseBothWith, Settings = settings };
	end
	-- Front-end Lua has no other way into Bazaar's DLL; see host/CivHostEngine.h.
	local ok, applied = pcall(UI.GetMapPreview, "bazaar:apply", order);
	if not ok or applied == nil then
		print("Bazaar did not answer the request to reload the plugins: " .. tostring(applied));
		Controls.ReloadNote:SetText("Bazaar did not answer, so the plugins were not reloaded.");
		return;
	end
	Controls.ReloadNote:SetText("");
	Refresh();
end
Controls.ReloadButton:RegisterCallback( Mouse.eLClick, Apply );

-- Bazaar copies the screen this one replaced, from another mod or the game, under a name of its own.
local function OpenNextSetup()
	if Changed() then
		Apply();
	end
	if g_NextSetup == nil then
		local ok, path = pcall(function()
			return UI.GetMapPreview("bazaar:nextsetup");
		end);
		if not ok or type(path) ~= "string" then
			print("Bazaar could not open Advanced Setup: " .. tostring(path));
			Controls.ReloadNote:SetText("Bazaar could not open Advanced Setup. Details are in Logs\\Bazaar.log.");
			return;
		end
		local loaded, context = pcall(function() return ContextPtr:LoadNewContext(path); end);
		if not loaded or context == nil then
			print("Bazaar could not open Advanced Setup: " .. tostring(context));
			Controls.ReloadNote:SetText("Bazaar could not open Advanced Setup. Details are in Logs\\Lua.log.");
			return;
		end
		g_NextSetup = context;
		g_NextSetup:SetHide(true);
	end
	UIManager:QueuePopup(g_NextSetup, PopupPriority.AdvancedSetup + 1);
end
Controls.ContinueButton:RegisterCallback( Mouse.eLClick, OpenNextSetup );

local function Close()
	if Changed() then
		Apply();
	end
	UIManager:DequeuePopup( ContextPtr );
end
Controls.BackButton:RegisterCallback( Mouse.eLClick, Close );

ContextPtr:SetShowHideHandler(function(isHiding)
	if not isHiding then
		CloseSettingsPanel();
		Controls.ReloadNote:SetText("");
		Refresh();
	end
end);

ContextPtr:SetInputHandler(function(uiMsg, wParam, lParam)
	if uiMsg == KeyEvents.KeyDown and wParam == Keys.VK_ESCAPE then
		if g_Editing then
			OnSettingsCancel();
		else
			Close();
		end
	end
	return true;
end);
