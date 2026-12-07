main()
{
    precachemodel("tag_origin");
    precacheshader("white");
    initdvars();
    deletehurttriggers();
    maps\mp\gametypes\cj_menu::init();
    level thread onPlayerConnect();
}

initdvars()
{
    MakeDvarServerInfo("fx_enable", 0);    // Disable effects e.g. RPG smoke
    MakeDvarServerInfo("r_dof_enable", 0); // Disable depth of field

    // Bounces (CodXe IW5: System Link and split screen only, never on Xbox LIVE)
    setdvar("sv_enableBounces", 1);
    setdvar("sv_allAnglesBounces", 1);

    setdvar("player_sprintUnlimited", 1);
    setdvar("jump_slowdownEnable", 0);
    setdvar("bg_fallDamageMinHeight", 9998);
    setdvar("bg_fallDamageMaxHeight", 9999);
    setdvar("testClients_doAttack", 0);
    setdvar("testClients_doCrouch", 0);
    setdvar("testClients_doMove", 0);
    setdvar("jump_height", 39); // Old School Mode off at every map start
}

deletehurttriggers()
{
    foreach (ent in getentarray())
    {
        // Death zones and radiation zones
        if (ent.classname == "trigger_hurt" || (isdefined(ent.targetname) && ent.targetname == "radiation"))
            ent delete ();
    }
}

onPlayerConnect()
{
    for (;;)
    {
        level waittill("connecting", player);
        player initplayeronce();
        player thread onPlayerSpawned();
    }
}

initplayeronce()
{
    if (isdefined(self.cj))
        return;

    self.cj = spawnstruct();
    self.cj.saves = [];
    self.cj.rpg_switched = false;
    self.cj.commands_initialized = false;
    self.cj.menu_open = false;
    self.cj.hud_on = true;
}

onPlayerSpawned()
{
    self endon("disconnect");

    for (;;)
    {
        self waittill("spawned_player");

        // The position bot of the menu only stands where it is put
        if (isdefined(self.pers["isBot"]))
        {
            self EnableGod();
            self freezecontrols(true);
            continue;
        }

        if (!isdefined(self.cj.welcomed))
        {
            self.cj.welcomed = true;
            self iprintlnbold("Welcome to CodJumper");
        }

        if (self.cj.menu_open)
            self maps\mp\gametypes\cj_menu::MenuClose();

        self SetupLoadout();
        self thread MonitorButtons();
        self thread MonitorCommands();
        self thread ReplenishAmmo();
        self thread RPGSwitch();
        self EnableGod();
        self thread StartHUD();
        self InitClientDvars();

        // Allow spectating all teams
        self allowspectateteam("allies", 1);
        self allowspectateteam("axis", 1);
        self allowspectateteam("freelook", 1);
        self allowspectateteam("none", 1);

        self setmovespeedscale(1);
    }
}

InitClientDvars()
{
    self setclientdvar("cg_fov", 68);
    self setclientdvars("loc_warnings", 0, "cg_drawSpectatorMessages", 0);   // No unlocalized text warnings, spectator icons
    self setclientdvars("aim_automelee_range", 0, "aim_slowdown_enabled", 0); // No melee lunge, no aim slowdown
    self setclientdvars("aim_lockon_enabled", 0, "cg_overheadNamesSize", 0);  // No aim lock-on, no overhead names
}

/**
 * Constantly replace the players ammo.
 */
ReplenishAmmo()
{
    self endon("disconnect");
    self endon("death");

    for (;;)
    {
        currentWeapon = self getCurrentWeapon(); // undefined if the player is mantling or on a ladder
        if (isdefined(currentWeapon))
            self giveMaxAmmo(currentWeapon);
        wait 1;
    }
}

SetupLoadout()
{
    self ClearPerks();
    self SetPerk("specialty_longersprint", 1, 1); // Longer sprint
    self SetPerk("specialty_falldamage", 1, 2);   // Disable fall damage

    self TakeAllWeapons();
    wait 0.05;

    // Give RPG
    self GiveWeapon("rpg_mp");
    self GiveWeapon("iw5_fnfiveseven_mp");
    wait 0.05;

    // Switch to it
    self SwitchToWeapon("iw5_fnfiveseven_mp");
}

MonitorButtons()
{
    self endon("disconnect");
    self endon("death");

    for (;;)
    {
        if (self.cj.menu_open)
        {
            self maps\mp\gametypes\cj_menu::MenuButtons();
        }
        else if (self IsUFO() && self UseButtonPressed())
        {
            self DisableBrushCollisionAtOrigin();
            wait 0.2;
        }
        else if (self ButtonPressedTwice("use"))
        {
            self maps\mp\gametypes\cj_menu::MenuOpen();
            wait 0.2;
        }
        else if (self FragButtonPressed())
        {
            self ToggleUFO();
            wait 0.2;
        }
        else if (self ButtonPressedTwice("melee"))
        {
            self SavePosition();
            wait 0.2;
        }
        else if (self SecondaryOffhandButtonPressed())
        {
            self LoadHeld();
            wait 0.2;
        }

        wait 0.05;
    }
}

MonitorCommands()
{
    self endon("disconnect");
    self endon("death");

    if (!IsDefined(self.cj.commands_initialized) || self.cj.commands_initialized != true)
    {
        self NotifyOnPlayerCommand("dpad_up", "+actionslot 1");
        self NotifyOnPlayerCommand("dpad_down", "+actionslot 2");
        self NotifyOnPlayerCommand("dpad_left", "+actionslot 3");
        self NotifyOnPlayerCommand("dpad_right", "+actionslot 4");

        self.cj.commands_initialized = true;
    }

    for (;;)
    {
        button = self common_scripts\utility::waittill_any_return("dpad_up", "dpad_down", "dpad_left", "dpad_right");
        if (self.cj.menu_open)
            continue;
        switch (button)
        {
        case "dpad_up":
            self DeleteClones();
            self CreateClone();
            break;
        case "dpad_down":
            ToggleOldschool();
            break;
        case "dpad_left":
            self Backflip();
            break;
        case "dpad_right":
            self CyclePistol();
            break;
        }
    }
}

/**
 * Backflip: the player rides a tag_origin model that turns its pitch through 360 degrees while it moves up and back.
 */
Backflip()
{
    if (isdefined(self.cj.flipping) || self IsUFO() || self ismantling())
        return;
    self.cj.flipping = true;

    velocity = self getvelocity();
    angles = self getplayerangles();
    back = anglestoforward((0, angles[1], 0)) * -1;
    start = self.origin;
    apex = playerphysicstrace(start, start + (0, 0, 56));
    end = playerphysicstrace(apex, apex + back * 64);

    rig = spawn("script_model", start);
    rig setmodel("tag_origin");
    rig.angles = angles;
    self playerlinktodelta(rig, "tag_origin", 1, 0, 0, 0, 0);
    rig rotatepitch(-360, 0.6);

    // 12 steps of 0.05 s: up to the apex in the first half, back along the way down
    for (i = 1; i <= 12; i++)
    {
        if (i <= 6)
            pos = start + (apex - start) * sin(i * 15);
        else
            pos = apex + (end - apex) * ((i - 6) / 6.0);
        rig moveto(pos, 0.05);
        wait 0.05;
    }

    self unlink();
    self setplayerangles(angles);
    self setvelocity((velocity[0], velocity[1], 0));
    rig delete ();
    self.cj.flipping = undefined;
}

CreateClone()
{
    if (!isdefined(self.cj.clones))
        self.cj.clones = [];

    body = self ClonePlayer(100000);
    self.cj.clones[self.cj.clones.size] = body;
}

DeleteClones()
{
    if (!isdefined(self.cj.clones))
        self.cj.clones = [];

    foreach (clone in self.cj.clones)
        clone delete ();
    self.cj.clones = [];
}

CyclePistol()
{
    pistols =
        [ "iw5_p99_mp", "iw5_deserteagle_mp", "iw5_44magnum_mp", "iw5_usp45_mp", "iw5_mp412_mp", "iw5_fnfiveseven_mp" ];

    weapons = self getweaponslistall();
    current_pistol = "";
    foreach (weapon in weapons)
    {
        if (weapon != "rpg_mp")
        {
            current_pistol = weapon;
        }
    }

    foreach (index, pistol in pistols)
    {
        if (pistol == current_pistol)
        {
            next_index = (index + 1) % pistols.size;
            next_pistol = pistols[next_index];
            self TakeWeapon(current_pistol);
            wait 0.05;
            self GiveWeapon(next_pistol);
            wait 0.05;
            self SwitchToWeapon(next_pistol);
            self iprintln("Switched to " + next_pistol);
            return;
        }
    }
}

SetClientFlags(value)
{
    self GetViewmodel("setclientflags", value);
}

GetClientFlags()
{
    return self GetViewmodel("getclientflags");
}

SetEntityFlags(value)
{
    self GetViewmodel("setentityflags", value);
}

GetEntityFlags()
{
    return self GetViewmodel("getentityflags");
}

DisableBrushCollisionAtOrigin()
{
    self GetViewmodel("disablebrushcollisionatorigin");
}

ToggleUFO()
{
    FL_UFO = 1 << 1;
    clientflags = self GetClientFlags();
    clientflags ^= FL_UFO;
    self SetClientFlags(clientflags);
    if (clientflags & FL_UFO)
        self iprintln("ufomode ON");
    else
        self iprintln("ufomode OFF");
}

IsUFO()
{
    FL_UFO = 1 << 1;
    return self GetClientFlags() & FL_UFO;
}

EnableGod()
{
    FL_GODMODE = 1 << 0;
    entityflags = self GetEntityFlags();
    entityflags |= FL_GODMODE;
    self SetEntityFlags(entityflags);
}

ButtonDown(button)
{
    if (button == "use")
        return self UseButtonPressed();
    return self MeleeButtonPressed();
}

/**
 * Check if a button is pressed twice within 500ms.
 */
ButtonPressedTwice(button)
{
    if (!self ButtonDown(button))
        return false;

    // Wait for the button to be released after the first press
    while (self ButtonDown(button))
        wait 0.05;

    // Now, wait for a second press within 500ms
    for (elapsed_time = 0; elapsed_time < 0.5; elapsed_time += 0.05)
    {
        if (self ButtonDown(button))
            return true;
        wait 0.05;
    }
    return false;
}

SavePosition()
{
    if (!self isonground())
        return;

    // Create save struct
    save = spawnstruct();
    save.origin = self.origin;
    save.angles = self getplayerangles();

    self.cj.saves[self.cj.saves.size] = save;

    // Keep the newest 50
    if (self.cj.saves.size > 50)
    {
        saves = [];
        for (i = 1; i < self.cj.saves.size; i++)
            saves[saves.size] = self.cj.saves[i];
        self.cj.saves = saves;
    }

    self IPrintLn("^5" + self.cj.saves.size + "^7 saved.");
}

/**
 * LB loads the newest save; while LB is held, each X press loads the one before.
 */
LoadHeld()
{
    if (self IsUFO())
        return;
    if (self.cj.saves.size == 0)
    {
        self IPrintLn("^1Error: No saved positions found");
        return;
    }

    savenum = self.cj.saves.size;
    self LoadPosition(savenum);
    while (self SecondaryOffhandButtonPressed())
    {
        if (self UseButtonPressed())
        {
            savenum--;
            if (savenum < 1)
                savenum = self.cj.saves.size;
            self LoadPosition(savenum);
            self IPrintLn("^5" + savenum + "^7 loaded.");
            while (self UseButtonPressed())
                wait 0.05;
        }
        wait 0.05;
    }
}

LoadPosition(savenum)
{
    save = self.cj.saves[savenum - 1];

    // Apply the saved position
    self SetVelocity((0, 0, 0));
    wait 0.05;
    self setplayerangles(save.angles);
    self setorigin(save.origin);

    if (self.cj.rpg_switched)
    {
        self switchToWeapon("rpg_mp");
        self.cj.rpg_switched = false;
    }
}

RPGSwitch()
{
    self endon("death");
    self endon("disconnect");

    for (;;)
    {
        self waittill("weapon_fired");

        if (self GetCurrentWeapon() != "rpg_mp")
            continue;

        self.cj.rpg_switched = true;

        weapons = self getweaponslistall();
        foreach (weapon in weapons)
        {
            if (weapon != "rpg_mp")
            {
                self SwitchToWeapon(weapon);
                break;
            }
        }

        wait 0.5;
        self SetWeaponAmmoClip("rpg_mp", 1);
    }
}

GetSpeed2D()
{
    velocity = self getVelocity();
    horizontalSpeed = int(sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]));
    return horizontalSpeed;
}

StartHUD()
{
    self endon("disconnect");
    self endon("death");

    // IMPORTANT: Destroy old HUD elements if they exist
    if (isdefined(self.cj.speed_hudelem))
        self.cj.speed_hudelem destroy();
    if (isdefined(self.cj.z_origin_hudelem))
        self.cj.z_origin_hudelem destroy();

    self.cj.speed_hudelem = self HudNumber(453);
    self.cj.z_origin_hudelem = self HudNumber(465);

    for (;;)
    {
        self.cj.speed_hudelem SetValue(self GetSpeed2D());
        self.cj.z_origin_hudelem SetValue(self.origin[2]);
        wait 0.05;
    }
}

HudNumber(y)
{
    elem = self maps\mp\gametypes\_hud_util::createFontString("small", 1.2);
    elem.alignX = "left";
    elem.alignY = "top";
    elem.horzAlign = "fullscreen";
    elem.vertAlign = "fullscreen";
    elem.alpha = 0;
    if (self.cj.hud_on)
        elem.alpha = 0.35;
    elem.x = 0;
    elem.y = y;
    elem.color = (1, 1, 1);
    return elem;
}

ToggleHUD()
{
    self.cj.hud_on = !self.cj.hud_on;
    alpha = 0;
    if (self.cj.hud_on)
        alpha = 0.35;
    if (isdefined(self.cj.speed_hudelem))
        self.cj.speed_hudelem.alpha = alpha;
    if (isdefined(self.cj.z_origin_hudelem))
        self.cj.z_origin_hudelem.alpha = alpha;
    if (self.cj.hud_on)
        self iPrintln("Speedometer [^2ON^7]");
    else
        self iPrintln("Speedometer [^1OFF^7]");
}

ToggleOldschool()
{
    jump_height = getDvarInt("jump_height");
    if (jump_height == 39)
    {
        setDvar("jump_height", 64);
        iPrintln("Old School Mode [^2ON^7]");
    }
    else
    {
        setDvar("jump_height", 39);
        iPrintln("Old School Mode [^1OFF^7]");
    }
}
