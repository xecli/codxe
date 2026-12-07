// CodJumper menu: double X opens it; LT/RT move, X chooses, RS goes back (closes on the main page).
// Pages are built once per map and shared by every player; a page's text is sent only when the page changes.

init()
{
    level.cj_menu = [];

    AddPage("main", "CodJumper", undefined);
    AddItem("main", "Bounces", ::ToggleServerDvar, "sv_enableBounces");
    AddItem("main", "All-angle bounces", ::ToggleServerDvar, "sv_allAnglesBounces");
    AddItem("main", "Old School Mode", ::OldSchool, undefined);
    AddItem("main", "Speedometer", maps\mp\gametypes\cj::ToggleHUD, undefined);
    AddItem("main", "G-flip bind", maps\mp\gametypes\cj::ToggleGflip, undefined);
    AddItem("main", "Cycle pistol", ::CyclePistol, undefined);
    AddItem("main", "Clones", ::OpenPage, "clones");
    AddItem("main", "Position bot", ::OpenPage, "bot");
    AddItem("main", "Menu colour", ::OpenPage, "colour");

    AddPage("clones", "Clones", "main");
    AddItem("clones", "Spawn clone", maps\mp\gametypes\cj::CreateClone, undefined);
    AddItem("clones", "Remove clones", maps\mp\gametypes\cj::DeleteClones, undefined);

    AddPage("bot", "Position bot", "main");
    AddItem("bot", "Put the bot here", ::SpawnBot, undefined);
    AddItem("bot", "Remove the bot", ::RemoveBot, undefined);

    AddPage("colour", "Menu colour", "main");
    AddItem("colour", "Sky blue", ::SetColour, (0, 0.75, 1));
    AddItem("colour", "Green", ::SetColour, (0, 0.82, 0.38));
    AddItem("colour", "Red", ::SetColour, (1, 0, 0));
    AddItem("colour", "Orange", ::SetColour, (1, 0.65, 0));
    AddItem("colour", "Gold", ::SetColour, (1, 0.84, 0));
    AddItem("colour", "Pink", ::SetColour, (1, 0.1, 0.5));
    AddItem("colour", "Purple", ::SetColour, (0.35, 0, 0.82));
    AddItem("colour", "White", ::SetColour, (1, 1, 1));

    foreach (page in level.cj_menu)
    {
        page.text = "";
        foreach (label in page.labels)
            page.text += label + "\n";
    }
}

AddPage(key, title, parent)
{
    page = spawnstruct();
    page.title = title;
    page.parent = parent;
    page.labels = [];
    page.funcs = [];
    page.args = [];
    level.cj_menu[key] = page;
}

AddItem(key, label, func, arg)
{
    page = level.cj_menu[key];
    n = page.labels.size;
    page.labels[n] = label;
    page.funcs[n] = func;
    page.args[n] = arg;
}

MenuOpen()
{
    if (!isdefined(self.cj.menu_colour))
        self.cj.menu_colour = (0, 0.75, 1);

    self.cj.menu_open = true;
    self freezecontrols(true);

    self.cj.menu_bg = self MenuElem(0, (0, 0, 0), 0.5);
    self.cj.menu_bg setshader("white", 150, 480);
    self.cj.menu_bar = self MenuElem(0, self.cj.menu_colour, 0.7);
    self.cj.menu_bar setshader("white", 150, 17);
    self.cj.menu_title = self MenuElem(36, (1, 1, 1), 1);
    self.cj.menu_title.font = "objective";
    self.cj.menu_title.fontscale = 1.6;
    self.cj.menu_text = self MenuElem(72, (1, 1, 1), 1);
    self.cj.menu_text.font = "small";
    self.cj.menu_text.fontscale = 1.2;

    self ShowPage("main");
}

MenuElem(y, colour, alpha)
{
    elem = newclienthudelem(self);
    elem.alignX = "left";
    elem.alignY = "top";
    elem.horzAlign = "fullscreen";
    elem.vertAlign = "fullscreen";
    elem.x = 490;
    elem.y = y;
    elem.color = colour;
    elem.alpha = alpha;
    elem.sort = 1;
    return elem;
}

MenuClose()
{
    self.cj.menu_bg destroy();
    self.cj.menu_bar destroy();
    self.cj.menu_title destroy();
    self.cj.menu_text destroy();
    self.cj.menu_open = false;
    self freezecontrols(false);
}

ShowPage(key)
{
    self.cj.menu_page = key;
    self.cj.menu_cursor = 0;
    page = level.cj_menu[key];
    self.cj.menu_title settext(page.title);
    self.cj.menu_text settext(page.text);
    self MoveBar();
}

MoveBar()
{
    // The small font at scale 1.2 is 14.4 units per row
    self.cj.menu_bar.y = 70 + self.cj.menu_cursor * 14.4;
}

/**
 * Called from the button loop of cj.gsc while the menu is open.
 */
MenuButtons()
{
    page = level.cj_menu[self.cj.menu_page];

    if (self AdsButtonPressed())
    {
        self.cj.menu_cursor--;
        if (self.cj.menu_cursor < 0)
            self.cj.menu_cursor = page.labels.size - 1;
        self MoveBar();
        wait 0.15;
    }
    else if (self AttackButtonPressed())
    {
        self.cj.menu_cursor++;
        if (self.cj.menu_cursor >= page.labels.size)
            self.cj.menu_cursor = 0;
        self MoveBar();
        wait 0.15;
    }
    else if (self UseButtonPressed())
    {
        n = self.cj.menu_cursor;
        if (isdefined(page.args[n]))
            self [[page.funcs[n]]] (page.args[n]);
        else
            self [[page.funcs[n]]] ();
        while (self UseButtonPressed())
            wait 0.05;
    }
    else if (self MeleeButtonPressed())
    {
        if (isdefined(page.parent))
            self ShowPage(page.parent);
        else
            self MenuClose();
        while (self MeleeButtonPressed())
            wait 0.05;
    }
}

OpenPage(key)
{
    self ShowPage(key);
}

OldSchool()
{
    maps\mp\gametypes\cj::ToggleOldschool();
}

CyclePistol()
{
    self thread maps\mp\gametypes\cj::CyclePistol();
}

SetColour(colour)
{
    self.cj.menu_colour = colour;
    self.cj.menu_bar.color = colour;
}

ToggleServerDvar(dvar)
{
    if (!self ishost())
    {
        self iprintln("^1Only the host can change this");
        return;
    }
    if (getdvarint(dvar))
    {
        setdvar(dvar, 0);
        self iprintln(dvar + " [^1OFF^7]");
    }
    else
    {
        setdvar(dvar, 1);
        self iprintln(dvar + " [^2ON^7]");
    }
}

SpawnBot()
{
    self thread SpawnBotThread();
}

SpawnBotThread()
{
    self endon("disconnect");

    origin = self.origin;
    angles = self getplayerangles();
    yaw = angles[1];

    if (!isdefined(level.cj_bot))
    {
        bot = addtestclient();
        if (!isdefined(bot))
        {
            self iprintln("^1Could not add a bot");
            return;
        }
        bot.pers["isBot"] = true;
        bot thread BotJoin();
        level.cj_bot = bot;
    }

    for (i = 3; i > 0; i--)
    {
        self iprintln("Bot moves here in ^2" + i);
        wait 1;
    }
    if (!isdefined(level.cj_bot) || !isalive(level.cj_bot))
    {
        self iprintln("^1The bot has not spawned yet");
        return;
    }
    level.cj_bot setorigin(origin);
    level.cj_bot setplayerangles((0, yaw, 0));
}

BotJoin()
{
    self endon("disconnect");

    while (!isdefined(self.pers["team"]))
        wait 0.05;
    wait 0.1;
    self notify("menuresponse", game["menu_team"], "axis");
    wait 0.5;
    self notify("menuresponse", game["menu_changeclass"], "class0");
}

RemoveBot()
{
    if (!isdefined(level.cj_bot))
        return;
    kick(level.cj_bot getentitynumber());
    level.cj_bot = undefined;
}
