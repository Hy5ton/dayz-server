class BTRecord
{
    string uid, nick;
    int kills, deaths, tk, zoneDeaths, games, wins, draws;
}
class BTBook
{
    ref array<ref BTRecord> rows = new array<ref BTRecord>;
}
class BTPermissions
{
    ref array<string> admins = new array<string>;
}
void main()
{
    Hive ce = CreateHive();
    if (ce) ce.InitOffline();
}
class PDRSRules
{
    ref array<vector> zone;
    int spareMags, ammoSets, outsideSeconds;
    int roundSeconds, breakSeconds, wins;
    vector red, blue, lobby;
    vector flagPosition;
    ref array<vector> flagPositions;
    ref array<string> guns;
}
// Loadouts are server-owned JSON data. No client PBO edits are necessary.
class BTPresetWeapon
{
    string gun;
    string magazine;
    string ammo;
    ref array<string> parts;
    ref array<string> optics;
    ref array<string> extras;
    bool opticBattery;
    int extraMags;
    // Explicit magazine preferences, then all public candidates from the live gun config.
    ref array<string> magazines;
    // Alternative muzzle items: stop after the first successfully created attachment.
    ref array<string> muzzles;
    ref array<string> muzzleFallbacks;
    int spareMags;
    bool autoMagazine; // e.g. M24: detachable vs internal determined on this installed build
}
class BTPreset
{
    string name;
    string jacket, pants, helmet, helmetCover, vest, vestPouch, backpack, gloves, boots;
    ref BTPresetWeapon rifle;
    ref BTPresetWeapon sniper;
    bool singleWeapon;
    bool manualOnly; // selectable by everybody, never assigned automatically
    bool available; // runtime validation only
}
class BTPresetSupply
{
    string className;
    int count;
}
class BTPresetBook
{
    ref array<ref BTPreset> red;
    ref array<ref BTPreset> blue;
    ref array<ref BTPresetSupply> medical;
    string redCargoFallback;
    string blueCargoFallback;
}
// No player or item references in delayed kit work: account and phase only.
class BTPendingKit
{
    int phase;
    int due;
    int presetIndex = -1;
    bool largeBag;
    bool compactMags;
    bool respawn;
}
class PDRSMission: MissionServer
{
    ref PDRSRules cfg = new PDRSRules;
    ref BTPresetBook presets = new BTPresetBook;
    // Stored per account during this server session; the same kit is restored next round.
    ref map<string,int> preferredPreset = new map<string,int>;
    ref map<string,int> issuedPreset = new map<string,int>;
    ref map<string,bool> largerBagNeeded = new map<string,bool>;
    ref map<string,bool> compactMagsNeeded = new map<string,bool>;
    ref map<string, PlayerBase> active = new map<string, PlayerBase>;
    ref array<string> awaitingRespawn = new array<string>;
    ref map<string, int> sides = new map<string, int>;
    ref array<Man> online = new array<Man>;
    int redWins, blueWins, deadline, rounds;
    bool live;
    bool practice;
    ref array<string> participated = new array<string>;
    bool signalled;
    int bannerUntil;
    string banner;

    int lobbySlot;

    ref BTBook book = new BTBook;
    ref BTPermissions permissions = new BTPermissions;
    ref array<EntityAI> issued = new array<EntityAI>;
    bool hooksRegistered;
    bool stopping;
    int emptySince = -1;
    bool stopAnnounced;
    int restartAt;
    int restartExitAt;
    PDRS_RoundFlag roundFlag;
    ref array<vector> flagSites = new array<vector>;
    int currentFlagSite = -1;
    int pendingFlagSite = -1;
    ref map<string, ref BTPendingKit> kitTickets = new map<string, ref BTPendingKit>;
    ref array<string> seats = new array<string>;
    bool paused, dirty;
    int nextSave;
    void InitTools()
    {
        string err;
        dirty=true;
        SaveBook();
        Print("[TVT] Player statistics reset for this server session");
        if (!JsonFileLoader<BTPermissions>.LoadFile("$profile:BT_admins.json",permissions,err) || !permissions.admins)
        {
            Print("[TVT] Admin list unavailable; no admins. " + err);
            permissions=new BTPermissions;
        }
        PlayerBase.BT_Death.Insert(BT_Killed);
        Print("[TVT] admins " + permissions.admins.Count() + " players " + book.rows.Count());
    }
    void SaveBook()
    {
        if (!dirty) return;
        string err;
        if (JsonFileLoader<BTBook>.SaveFile("$profile:BT_stats.json",book,err)) dirty=false;
        else Print("[TVT] Stats save failed: " + err);
    }
    BTRecord Record(string uid)
    {
        foreach (BTRecord found: book.rows)
            if (found && found.uid==uid) return found;
        BTRecord row=new BTRecord;
        row.uid=uid;
        book.rows.Insert(row);
        dirty=true;
        return row;
    }
    void Register(PlayerBase p, string uid, string nick)
    {
        p.BT_UID=uid;
        if (seats.Find(uid)<0) seats.Insert(uid);
        BTRecord rec=Record(uid);
        if (rec.nick!=nick) { rec.nick=nick; dirty=true; }
    }
    void CountKill(string id, string attacker, bool outside)
    {
        BTRecord victim=Record(id);
        victim.deaths++;
        if (outside) victim.zoneDeaths++;
        else if (attacker!="" && attacker!=id && participated.Find(attacker)>=0)
        {
            BTRecord killerRow=Record(attacker);
            if (sides.Get(attacker)==sides.Get(id)) killerRow.tk++;
            else killerRow.kills++;
        }
        dirty=true;
    }
    void BT_Killed(PlayerBase victim, Object killer)
    {
        if (!victim || victim.BT_UID=="") return;
        string uid=victim.BT_UID;
        if (!active.Contains(uid) || active.Get(uid)!=victim) return;
        active.Remove(uid);
        kitTickets.Remove(uid);
        if (awaitingRespawn.Find(uid)<0) awaitingRespawn.Insert(uid);
        if (!live || practice) return;
        PlayerBase attacker=PlayerBase.Cast(killer);
        EntityAI weapon=EntityAI.Cast(killer);
        if (!attacker && weapon) attacker=PlayerBase.Cast(weapon.GetHierarchyRootPlayer());
        string enemy="";
        if (attacker) enemy=attacker.BT_UID;
        CountKill(uid,enemy,victim.BT_Warning == -1);
        SaveBook();
    }
    void ScoreRound(int winner)
    {
        foreach (string uid: participated)
        {
            BTRecord row=Record(uid);
            row.games++;
            if (!winner) row.draws++;
            else if (sides.Get(uid)==winner) row.wins++;
        }
        dirty=true;
        SaveBook();
    }
    bool Inside(vector pos)
    {
        int n=cfg.zone.Count();
        vector a=cfg.zone[n - 1];
        bool contained=false;
        foreach (vector b: cfg.zone)
        {
            float dx=b[0] - a[0];
            float dz=b[2] - a[2];
            float px=pos[0] - a[0];
            float pz=pos[2] - a[2];
            if (Math.AbsFloat(dx*pz - dz*px)<0.001 && px*(px - dx)<=0 && pz*(pz - dz)<=0) return true;
            if ((a[2]>pos[2]) != (b[2]>pos[2]))
            {
                if (px < dx*pz/dz) contained=!contained;
            }
            a=b;
        }
        return contained;
    }
    bool CheckZone(PlayerBase p,int now)
    {
        if (Inside(p.GetPosition()))
        {
            if (p.BT_OutsideEnd) p.MessageStatus("Вы снова в игровой зоне");
            p.BT_OutsideEnd=0;
            p.BT_Warning=0;
            return true;
        }
        if (!p.BT_OutsideEnd) p.BT_OutsideEnd=now+cfg.outsideSeconds;
        p.BT_Warning=p.BT_OutsideEnd - now;
        if (p.BT_Warning==cfg.outsideSeconds || p.BT_Warning==10 || p.BT_Warning==5)
            p.MessageStatus("За границей арены! Осталось " + p.BT_Warning + " сек.");
        if (now<p.BT_OutsideEnd) return true;
        p.BT_Warning=-1;
        p.SetAllowDamage(true);
        p.SetHealth("","Health",0);
        return false;
    }
    void TrackKit(PlayerBase p)
    {
        array<EntityAI> inventory=new array<EntityAI>;
        p.GetInventory().EnumerateInventory(InventoryTraversalType.PREORDER,inventory);
        foreach (EntityAI item:inventory)
        {
            if (!item || item==p || item.IsMan()) continue;
            // Track for CE lifetime marking once loose, never shorten a worn item.
            if (issued.Find(item)<0) issued.Insert(item);
        }
    }
    void ScheduleCleanup()
    {
        int marked=0;
        foreach (EntityAI item:issued)
        {
            if (!item || item.IsMan() || item.GetHierarchyParent()) continue;
            item.SetLifetime(45);
            marked++;
        }
        issued.Clear();
        Print("[TVT] CE cleanup marked loose items " + marked + "; corpses managed by engine");
    }
    bool Manager(string id)
    {
        return id!="" && permissions.admins.Find(id)>=0;
    }
    void Reply(PlayerBase p,string message)
    {
        if (!p || !p.GetIdentity()) return;
        GetGame().RPCSingleParam(p,PlayerBase.BT_REPLY,new Param1<string>("[BT] " + message),true,p.GetIdentity());
    }
    string Summary(BTRecord r)
    {
        return r.nick+" | K "+r.kills+" / D "+r.deaths+" / TK "+r.tk+" / Зона "+r.zoneDeaths+" / Победы "+r.wins+" из "+r.games+" / Ничьи "+r.draws;
    }
    void HandleCommand(PlayerIdentity sender, Object target, ParamsReadContext ctx)
    {
        if (!sender || target) return;
        string raw;
        if (!ctx.Read(raw) || raw.Length()>80) return;
        string uid=sender.GetId();
        if (uid=="") return;
        foreach (Man person: online)
        {
            PlayerBase client=PlayerBase.Cast(person);
            if (!client || !client.GetIdentity() || client.BT_Offline || !client.IsAlive()) continue;
            if (client.GetIdentity().GetId()!=uid) continue;
            int ms=GetGame().GetTime();
            if (ms<client.BT_NextCommand) return;
            client.BT_NextCommand=ms+700;
            Reply(client,ExecuteBT(client,uid,raw));
            return;
        }
    }
    string ExecuteBT(PlayerBase client,string uid,string raw)
    {
        array<string> parts=new array<string>;
        raw.Split(" ",parts);
        if (!parts.Count() || parts[0]!="!bt") return "Формат: !bt help";
        string op="help";
        if (parts.Count()>1) op=parts[1];
        if (op=="help") return "!bt presets / preset N / stats / top / pos / zone / id / status / admin";
        if (op=="presets" || op=="preset") return PresetCommand(client,uid,op,parts);
        if (op=="id") return "ID: " + uid;
        if (op=="stats") return Summary(Record(uid));
        if (op=="zone")
        {
            if (Inside(client.GetPosition())) return "Внутри арены";
            if (client.BT_AtLobby) return "Лобби. Таймер выхода не действует";
            return "Вне арены. Вернись к оранжевой границе!";
        }
        if (op=="pos") return "XYZ " + client.GetPosition().ToString();
        if (op=="top")
        {
            array<string> shown=new array<string>;
            string top="";
            for (int i=0; i<3; i++)
            {
                BTRecord best=null;
                foreach (BTRecord candidate: book.rows)
                {
                    if (!candidate || !candidate.games || shown.Find(candidate.uid)>=0) continue;
                    if (!best || candidate.kills>best.kills || (candidate.kills==best.kills && candidate.wins>best.wins)) best=candidate;
                }
                if (!best) break;
                shown.Insert(best.uid);
                top+=best.nick+" ("+best.kills+")  ";
            }
            if (top=="") return "Нет завершённых раундов";
            return "Топ по убийствам: " + top;
        }
        if (op=="status")
        {
            string phase="Ожидание";
            if (paused) phase="Пауза";
            else if (practice) phase="Тренировка";
            else if (live) phase="Бой";
            else if (deadline) phase="Разминка";
            return phase+" | "+redWins+":"+blueWins+" | До "+cfg.wins+" побед";
        }
        if (!Manager(uid)) return "Нет прав администратора";
        if (op=="admin") return "!bt hold / resume / start / restart / reset / list / team / clean / save";
        if (op=="list")
        {
            string listing="";
            int page=1;
            if (parts.Count()>2) page=parts[2].ToInt();
            if (page<1 || page>20) return "Пример: !bt list 1";
            int index=0;
            foreach (Man person: online)
            {
                PlayerBase who=PlayerBase.Cast(person);
                if (!who || who.BT_UID=="") continue;
                if (index >= page*3) break;
                if (index >= (page - 1)*3)
                {
                    int slot=seats.Find(who.BT_UID)+1;
                    int side=0;
                    if (sides.Contains(who.BT_UID)) side=sides.Get(who.BT_UID);
                    listing+="#"+slot+" "+Record(who.BT_UID).nick+" ["+side+"]  ";
                }
                index++;
            }
            if (!listing.Length()) return "Конец списка";
            return listing;
        }
        Print("[TVT ADMIN] "+uid+" "+op);
        if (op=="save")
        {
            SaveBook();
            if (dirty) return "Ошибка сохранения. Проверь script.log";
            return "Статистика сохранена";
        }
        if (op=="team")
        {
            if (!paused) return "Сначала !bt hold";
            if (parts.Count()!=4) return "Пример: !bt team 2 red";
            int idx=parts[2].ToInt() - 1;
            if (idx<0 || idx>=seats.Count()) return "Номер из !bt list не найден";
            int dest=0;
            if (parts[3]=="red") dest=1;
            if (parts[3]=="blue") dest=2;
            if (!dest) return "Сторона red или blue";
            string account=seats[idx];
            sides.Set(account,dest);
            issuedPreset.Remove(account);
            Print("[TVT ADMIN] slot "+parts[2]+" -> "+dest);
            return "Команда изменена: "+Record(account).nick+" / "+parts[3];
        }
        if (op=="start")
        {
            if (paused || live || !deadline || !active.Count()) return "Сейчас нет разминки";
            deadline=GetGame().GetTime()/1000;
            return "Старт на следующем тике";
        }
        if (op=="resume")
        {
            if (!paused) return "Пауза не включена";
            paused=false;
            return "Автостарт включён";
        }
        if (op=="clean")
        {
            if (!paused) return "Очистка доступна после !bt hold";
            ScheduleCleanup();
            return "Предметы помечены для безопасной очистки CE; тела очищает движок";
        }
        if (op=="restart" || op=="reset" || op=="hold")
        {
            paused=op=="hold";
            live=false;
            roundFlag.BT_SetCaptureOpen(false);
            practice=false;
            deadline=0;
            bannerUntil=0;
            active.Clear();
            kitTickets.Clear();
            participated.Clear();
            foreach (Man body: online)
            {
                PlayerBase p=PlayerBase.Cast(body);
                if (p && p.IsAlive()) WaitHere(p);
            }
            ScheduleCleanup();
            if (op=="reset") { rounds=0; redWins=0; blueWins=0; }
            Say("Администратор остановил раунд: "+op);
            if (paused) return "Пауза до !bt resume";
            return "Новая разминка";
        }
        return "Неизвестная команда. !bt admin";
    }
    override void OnInit()
    {
        super.OnInit();

        Print("[TVT] 0.5 server round/sync hotfix + TF presets (vanilla fire modes) / arsenal v2 (24 presets) / merged");
        string configError;
        if (!JsonFileLoader<PDRSRules>.LoadFile("$mission:rules.json",cfg,configError))
        {
            Error("[TVT] " + configError);
            return;
        }
        if (!cfg.zone || cfg.zone.Count() < 3 || cfg.zone.Count() > 64 || cfg.breakSeconds < 1 || cfg.roundSeconds < 1 || cfg.wins < 1 || cfg.outsideSeconds < 1 || cfg.spareMags < 1 || cfg.spareMags > 10 || cfg.ammoSets < 1 || cfg.ammoSets > 4)
        {
            Error("[TVT] Invalid rules.json. Correct settings and restart.");
            return;
        }
        if (!LoadPresets())
        {
            Error("[TVT-PRESET] Invalid presets.json or missing mandatory classes. Check script.log.");
            return;
        }
        if (!Inside(cfg.red) || !Inside(cfg.blue) || Inside(cfg.lobby))
        {
            Error("[TVT] Invalid spawn or lobby position relative to zone");
            return;
        }
        if (!PreparePads(cfg.red) || !PreparePads(cfg.blue))
        {
            Error("[TVT] Not enough safe spawn positions. Check rules.json.");
            return;
        }
        if (!PrepareFlagSites() || !PlaceRoundFlag(0))
        {
            Error("[TVT] No usable round flag position. Check rules.json and script.log.");
            return;
        }
        restartAt=GetGame().GetTime()/1000 + SecondsUntilRestart();
        InitTools();
        PDRS_RoundFlag.BT_Captured.Insert(OnRoundFlagCaptured);
        GetDayZGame().Event_OnRPC.Insert(BT_OnJoin);
        hooksRegistered=true;
        Print("[TVT] Tactical Flava selectable presets");
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(Tick,1000,true);
    }
    void StopTVT()
    {
        if (stopping) return;
        stopping=true;
        if (hooksRegistered)
        {
            if (GetGame())
            {
                GetDayZGame().Event_OnRPC.Remove(BT_OnJoin);
                GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(Tick);
                GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(IssueRespawnKit);
            }
            if (PlayerBase.BT_Death) PlayerBase.BT_Death.Remove(BT_Killed);
            PDRS_RoundFlag.BT_Captured.Remove(OnRoundFlagCaptured);
            hooksRegistered=false;
        }
        SaveBook();
        // Release all custom references before the native mission/weapon teardown.
        kitTickets.Clear();
        preferredPreset.Clear();
        issuedPreset.Clear();
        largerBagNeeded.Clear();
        active.Clear();
        online.Clear();
        issued.Clear();
        participated.Clear();
        Print("[TVT] shutdown: callbacks detached; stats dirty=" + dirty + "; engine owns entity cleanup");
    }
    override void OnMissionFinish()
    {
        StopTVT();
        super.OnMissionFinish();
    }
    void BT_OnJoin(PlayerIdentity sender, Object target, int rpcType, ParamsReadContext ctx)
    {
        if (stopping || stopAnnounced) return;
        if (rpcType == PlayerBase.BT_COMMAND) { HandleCommand(sender,target,ctx); return; }
        if (rpcType != PlayerBase.BT_JOIN) return;
        if (!sender || target)
        {
            Print("[TVT] join rejected: invalid sender or target");
            return;
        }
        int choice;
        if (!ctx.Read(choice) || (choice != 1 && choice != 2))
        {
            Print("[TVT] join rejected: invalid selection");
            return;
        }
        string account = sender.GetId();
        if (account == "") return;
        array<Man> connected = new array<Man>;
        GetGame().GetPlayers(connected);
        foreach (Man person: connected)
        {
            PlayerBase client = PlayerBase.Cast(person);
            if (!client || !client.GetIdentity() || client.GetIdentity().GetId() != account) continue;
            if (!client.IsAlive() || client.BT_Offline || client.IsPlayerDisconnected()) break;
            BT_Accept(account,choice);
            return;
        }
        Print("[TVT] join deferred: sender is not ready");
    }
    void BT_Accept(string account, int choice)
    {
        if (Enroll(account,choice)) Print("[TVT] joined team " + choice);
        else if (sides.Contains(account)) Print("[TVT] already assigned team " + sides.Get(account));
    }
    ref array<vector> pads = new array<vector>;
    bool ClearPad(vector v)
    {
        if (!Inside(v) || GetGame().SurfaceIsSea(v[0],v[2]) || GetGame().SurfaceIsPond(v[0],v[2])) return false;
        for (int x=-1; x<=1; x+=2)
        {
            for (int z=-1; z<=1; z+=2)
            {
                if (Math.AbsFloat(GetGame().SurfaceY(v[0]+x,v[2]+z) - v[1]) > 0.28) return false;
            }
        }
        array<Object> omit = new array<Object>;
        if (GetGame().IsBoxCollidingGeometry(v+"0 1.55 0","0 0 0","3.4 2.8 3.4",ObjIntersectGeom,ObjIntersectView,omit)) return false;
        vector hit,normal;
        int component;
        if (DayZPhysics.RaycastRV(v+"0 45 0",v+"0 0.12 0",hit,normal,component,null,null,null,true,false,ObjIntersectGeom)) return false;
        return true;
    }
    bool PreparePads(vector center)
    {
        int begin = pads.Count();
        for (int r=0; r<=10; r++)
        {
            for (int i=-r; i<=r; i++)
            {
                for (int j=-r; j<=r; j++)
                {
                    if (Math.AbsInt(i)!=r && Math.AbsInt(j)!=r) continue;
                    vector v = center + Vector(i*3,0,j*3);
                    v[1] = GetGame().SurfaceY(v[0],v[2]);
                    if (!ClearPad(v)) continue;
                    pads.Insert(v+"0 0.2 0");
                    if (pads.Count()==begin+20)
                    {
                        Print("[TVT] 20 clear pads, first " + pads.Get(begin).ToString() + " radius steps " + r);
                        return true;
                    }
                }
            }
        }
        return false;
    }
    vector Spot(int team, int idx)
    {
        return pads.Get(team*20+idx);
    }
    bool PrepareFlagSites()
    {
        array<vector> positions=cfg.flagPositions;
        if (!positions || !positions.Count())
        {
            positions=new array<vector>;
            vector fallback=cfg.flagPosition;
            if (fallback==vector.Zero) fallback=(cfg.red+cfg.blue)*0.5;
            positions.Insert(fallback);
        }
        foreach (vector position:positions)
        {
            position[1]=GetGame().SurfaceY(position[0],position[2]);
            if (!ClearFlagSite(position))
            {
                Print("[TVT] Flag site obstructed or uneven: " + position.ToString());
                return false;
            }
            flagSites.Insert(position);
        }
        return flagSites.Count()>0;
    }
    bool ClearFlagSite(vector position)
    {
        for (int x=-1; x<=1; x++)
        {
            for (int z=-1; z<=1; z++)
            {
                vector sample=position+Vector(x*5,0,z*5);
                sample[1]=GetGame().SurfaceY(sample[0],sample[2]);
                if (Math.AbsFloat(sample[1] - position[1])>1.5 || !ClearPad(sample)) return false;
            }
        }
        return true;
    }
    bool PlaceRoundFlag(int index)
    {
        if (roundFlag && currentFlagSite==index) return true;
        vector position=flagSites.Get(index);
        PDRS_RoundFlag nextFlag=PDRS_RoundFlag.Cast(GetGame().CreateObjectEx("PDRS_RoundFlag",position,ECE_SETUP | ECE_NOPERSISTENCY_WORLD));
        if (!nextFlag) return false;
        if (!nextFlag.BT_Build())
        {
            GetGame().ObjectDelete(nextFlag);
            return false;
        }
        if (roundFlag) GetGame().ObjectDelete(roundFlag);
        roundFlag=nextFlag;
        currentFlagSite=index;
        foreach (Man person:online)
        {
            PlayerBase player=PlayerBase.Cast(person);
            if (player) player.BT_NextMap=0;
        }
        Print("[TVT] Round flag at " + position.ToString());
        return true;
    }
    bool HasClass(string configRoot, string className)
    {
        if (className=="") return false;
        return GetGame().ConfigIsExisting(configRoot+" "+className);
    }
    bool HasItem(string className)
    {
        return HasClass("CfgVehicles",className) || HasClass("CfgWeapons",className) || HasClass("CfgMagazines",className);
    }
    bool RequiredClass(string configRoot,string className,string context)
    {
        if (HasClass(configRoot,className)) return true;
        Print("[TVT-PRESET] missing " + configRoot + " " + className + " in " + context);
        return false;
    }
    array<ref BTPreset> PresetList(int team)
    {
        if (team==0) return presets.red;
        return presets.blue;
    }
    string CargoFallback(int team)
    {
        if (team==0) return presets.redCargoFallback;
        return presets.blueCargoFallback;
    }
    bool PublicMagazine(string name)
    {
        if (!HasClass("CfgMagazines",name)) return false;
        string path="CfgMagazines "+name;
        return GetGame().ConfigGetInt(path+" scope")==2 && GetGame().ConfigGetInt(path+" count")>0;
    }
    void AddMagazineCandidate(array<string> pool,array<string> declared,string name)
    {
        if (!PublicMagazine(name) || pool.Find(name)>=0) return;
        // A declared compatibility list takes precedence over guessed or historical classes.
        if (declared.Count()>0 && declared.Find(name)<0) return;
        pool.Insert(name);
    }
    void CollectMagazines(BTPresetWeapon spec,array<string> output)
    {
        output.Clear();
        array<string> declared=new array<string>;
        string path="CfgWeapons "+spec.gun+" magazines";
        if (GetGame().ConfigIsExisting(path)) GetGame().ConfigGetTextArray(path,declared);
        array<string> pool=new array<string>;
        if (spec.magazines)
        {
            foreach (string preferred:spec.magazines)
                AddMagazineCandidate(pool,declared,preferred);
        }
        AddMagazineCandidate(pool,declared,spec.magazine);
        foreach (string name:declared)
            AddMagazineCandidate(pool,declared,name);
        // Capacity comes from the current mod, not from the class-name suffix.
        // Do NOT call native GetMaxMagazineTypeName: configs may refer to absent mods.
        while (pool.Count()>0)
        {
            int best=0;
            int capacity=0;
            for (int i=0;i<pool.Count();i++)
            {
                int count=GetGame().ConfigGetInt("CfgMagazines "+pool.Get(i)+" count");
                if (count>capacity)
                {
                    best=i;
                    capacity=count;
                }
            }
            output.Insert(pool.Get(best));
            pool.RemoveOrdered(best);
        }
    }
    bool ValidateWeapon(BTPresetWeapon weapon,bool primary,string label)
    {
        if (!weapon) return false;
        if (!RequiredClass("CfgWeapons",weapon.gun,label)) return false;
        if (GetGame().ConfigGetInt("CfgWeapons "+weapon.gun+" scope")<2)
        {
            Print("[TVT-PRESET] non-public weapon "+weapon.gun+" in "+label);
            return false;
        }
        if (weapon.ammo!="" && !RequiredClass("CfgMagazines",weapon.ammo,label)) return false;
        if (primary && weapon.magazine=="" && !weapon.autoMagazine) return false;
        if (weapon.extraMags<0 || weapon.extraMags>6 || weapon.spareMags<0 || weapon.spareMags>10) return false;
        if (weapon.magazine=="" && !weapon.autoMagazine && (weapon.extraMags!=0 || weapon.ammo=="")) return false;
        if (weapon.magazine!="" || weapon.autoMagazine)
        {
            array<string> candidates=new array<string>;
            CollectMagazines(weapon,candidates);
            if (!candidates.Count() && weapon.magazine!="")
            {
                Print("[TVT-PRESET] no public magazine candidates for "+weapon.gun+" in "+label);
                return false;
            }
            if (candidates.Count()) Print("[TVT-PRESET] preferred capacity magazine "+candidates.Get(0)+" for "+weapon.gun);
        }
        if (!weapon.parts || !weapon.optics || !weapon.extras || !weapon.optics.Count()) return false;
        if (weapon.parts.Count()>10 || weapon.extras.Count()>14 || weapon.optics.Count()>6) return false;
        if (weapon.magazines && weapon.magazines.Count()>24) return false;
        if (weapon.muzzles && weapon.muzzles.Count()>12) return false;
        if (weapon.muzzleFallbacks && weapon.muzzleFallbacks.Count()>12) return false;
        foreach (string part: weapon.parts)
        {
            if (!HasItem(part))
            {
                Print("[TVT-PRESET] missing required part " + part + " in " + label);
                return false;
            }
        }
        bool anyOptic=false;
        foreach (string optic: weapon.optics)
        {
            if (HasItem(optic)) anyOptic=true;
        }
        if (!anyOptic) Print("[TVT-PRESET] no configured optics exist in " + label);
        return anyOptic;
    }
    // A missing cosmetic class may be replaced by the corresponding team-base
    // item; weapon/required-part failures invalidate the alternative preset.
    string WearClass(string wanted,string fallback,string label)
    {
        if (HasClass("CfgVehicles",wanted)) return wanted;
        if (fallback!="" && HasClass("CfgVehicles",fallback))
        {
            Print("[TVT-PRESET] wear fallback " + wanted + " -> " + fallback + " in " + label);
            return fallback;
        }
        Print("[TVT-PRESET] missing mandatory wear " + wanted + " in " + label);
        return "";
    }
    bool ValidatePreset(BTPreset spec,BTPreset baseline)
    {
        if (!spec || !baseline || spec.name=="" || spec.name.Length()>36) return false;
        spec.jacket=WearClass(spec.jacket,baseline.jacket,spec.name);
        spec.pants=WearClass(spec.pants,baseline.pants,spec.name);
        spec.helmet=WearClass(spec.helmet,baseline.helmet,spec.name);
        spec.vest=WearClass(spec.vest,baseline.vest,spec.name);
        spec.backpack=WearClass(spec.backpack,baseline.backpack,spec.name);
        spec.gloves=WearClass(spec.gloves,baseline.gloves,spec.name);
        spec.boots=WearClass(spec.boots,baseline.boots,spec.name);
        if (spec.jacket=="" || spec.pants=="" || spec.helmet=="" || spec.vest=="" || spec.backpack=="" || spec.gloves=="" || spec.boots=="") return false;
        if (!ValidateWeapon(spec.rifle,true,spec.name+" rifle")) return false;
        if (!spec.singleWeapon && !ValidateWeapon(spec.sniper,false,spec.name+" sniper")) return false;
        if (spec.singleWeapon && spec.sniper && spec.sniper.gun!="") return false;
        return true;
    }
    bool LoadPresets()
    {
        string err;
        if (!JsonFileLoader<BTPresetBook>.LoadFile("$mission:presets.json",presets,err))
        {
            Print("[TVT-PRESET] load failed " + err);
            return false;
        }
        if (!presets || !presets.red || !presets.blue || !presets.medical) return false;
        if (presets.red.Count()<1 || presets.red.Count()>32 || presets.blue.Count()<1 || presets.blue.Count()>32) return false;
        if (!presets.medical.Count() || presets.medical.Count()>20) return false;
        if (!RequiredClass("CfgVehicles",presets.redCargoFallback,"red cargo fallback")) return false;
        if (!RequiredClass("CfgVehicles",presets.blueCargoFallback,"blue cargo fallback")) return false;
        if (!RequiredClass("CfgVehicles","Armband_Red","team marker") || !RequiredClass("CfgVehicles","Armband_Blue","team marker")) return false;
        if (!RequiredClass("CfgVehicles","ChernarusMap","map")) return false;
        int supplyTotal=0;
        bool bandages=false;
        foreach (BTPresetSupply supply:presets.medical)
        {
            if (!supply || supply.count<1 || supply.count>10 || !RequiredClass("CfgVehicles",supply.className,"medical")) return false;
            supplyTotal+=supply.count;
            if (supply.className=="BandageDressing") bandages=true;
        }
        if (!bandages || supplyTotal>30) return false;
        for (int team=0;team<2;team++)
        {
            array<ref BTPreset> list=PresetList(team);
            BTPreset baseSpec=list.Get(0);
            if (!baseSpec || baseSpec.manualOnly || !ValidatePreset(baseSpec,baseSpec))
            {
                Print("[TVT-PRESET] mandatory baseline missing team " + team);
                return false;
            }
            baseSpec.available=true;
            Print("[TVT-PRESET] available team " + team + " #1 " + baseSpec.name);
            for (int i=1;i<list.Count();i++)
            {
                BTPreset spec=list.Get(i);
                if (!spec) continue;
                spec.available=ValidatePreset(spec,baseSpec);
                Print("[TVT-PRESET] team " + team + " #" + (i+1) + " " + spec.name + " available=" + spec.available);
            }
        }
        return true;
    }
    int PickPreset(PlayerBase p,int team)
    {
        array<ref BTPreset> list=PresetList(team);
        string uid=p.GetIdentity().GetId();
        int idx=0;
        if (preferredPreset.Contains(uid)) idx=preferredPreset.Get(uid);
        else
        {
            // Special kits stay opt-in. Anyone can choose them through !bt preset N.
            array<int> automatic=new array<int>;
            for (int i=0;i<list.Count();i++)
            {
                BTPreset option=list.Get(i);
                if (option && option.available && !option.manualOnly) automatic.Insert(i);
            }
            if (automatic.Count()>0) idx=automatic.Get(p.BT_Slot%automatic.Count());
            preferredPreset.Set(uid,idx);
        }
        if (idx<0 || idx>=list.Count() || !list.Get(idx) || !list.Get(idx).available) return 0;
        return idx;
    }
    string PresetCommand(PlayerBase client,string uid,string op,array<string> parts)
    {
        int team = TeamOf(client) - 1;
        if (team<0) return "Сначала выбери команду.";
        array<ref BTPreset> list=PresetList(team);
        if (op=="presets")
        {
            int pageSize=4;
            int pages = (list.Count() + pageSize - 1) / pageSize;
            int page=1;
            if (parts.Count()==3)
            {
                page=parts[2].ToInt();
                if (page<1 || page>pages || parts[2]!=page.ToString()) return "Страницы: !bt presets 1-"+pages.ToString();
            }
            else if (parts.Count()!=2) return "Формат: !bt presets [страница]";
            string listing="["+page.ToString()+"/"+pages.ToString()+"] ";
            int first = (page - 1) * pageSize;
            for (int i=first;i<first+pageSize && i<list.Count();i++)
            {
                BTPreset spec=list.Get(i);
                if (!spec) continue;
                int ordinal=i+1;
                listing+=ordinal.ToString()+": "+spec.name;
                if (!spec.available) listing+=" (недоступен)";
                listing+="  ";
            }
            return listing+" | !bt presets N / !bt preset N";
        }
        if (parts.Count()==2)
        {
            string current="ещё не выдан";
            if (issuedPreset.Contains(uid))
            {
                int last=issuedPreset.Get(uid);
                if (last>=0 && last<list.Count() && list.Get(last)) current=list.Get(last).name;
            }
            int next=PickPreset(client,team);
            int ordinalNext=next+1;
            return "Текущий: "+current+" | Следующий: "+ordinalNext.ToString()+" "+list.Get(next).name+" | !bt presets";
        }
        if (parts.Count()!=3) return "Формат: !bt preset N";
        int number=parts[2].ToInt();
        if (number<1 || number>list.Count() || parts[2]!=number.ToString()) return "Выбери номер из !bt presets";
        int index = number - 1;
        BTPreset chosen=list.Get(index);
        if (!chosen || !chosen.available) return "Пресет недоступен. Выбери другой: !bt presets";
        preferredPreset.Set(uid,index);
        return "Выбран "+chosen.name+". Будет выдан при следующей подготовке, не посреди боя.";
    }
    bool kitBuildOK;
    bool kitCargoFailed;
    EntityAI Attach(EntityAI parent, string name)
    {
        if (!parent) { kitBuildOK=false; return null; }
        EntityAI a = parent.GetInventory().CreateAttachment(name);
        if (!a) { kitBuildOK=false; Print("[TVT] FAILED attachment " + name); }
        return a;
    }
    EntityAI Give(PlayerBase p, string name)
    {
        EntityAI item = p.GetInventory().CreateInInventory(name);
        if (!item) { kitBuildOK=false; kitCargoFailed=true; Print("[TVT] FAILED cargo " + name); }
        return item;
    }
    bool CanChangeKit(PlayerBase p)
    {
        if (!p || !p.IsAlive() || p.IsUnconscious() || p.IsFireWeaponRaised()) return false;
        if (p.GetActionManager() && p.GetActionManager().GetRunningAction()) return false;
        if (p.GetWeaponManager() && p.GetWeaponManager().IsRunning()) return false;
        if (p.GetDayZPlayerInventory() && p.GetDayZPlayerInventory().IsProcessing()) return false;
        if (p.IsItemsToDelete()) return false;
        return true;
    }
    bool HasKit(PlayerBase p)
    {
        array<EntityAI> items=new array<EntityAI>;
        p.GetInventory().EnumerateInventory(InventoryTraversalType.PREORDER,items);
        foreach (EntityAI item:items)
            if (item && item!=p && !item.IsMan()) return true;
        return false;
    }
    void ClearKit(PlayerBase p)
    {
        GameInventory inventory=p.GetInventory();
        array<EntityAI> items=new array<EntityAI>;
        inventory.EnumerateInventory(InventoryTraversalType.LEVELORDER,items);
        InventoryLocation location=new InventoryLocation;
        // Deleting an equipped container also removes its contents.
        foreach (EntityAI item:items)
        {
            if (!item || item==p || item.IsMan()) continue;
            if (!item.GetInventory().GetCurrentInventoryLocation(location) || location.GetParent()!=p) continue;
            inventory.LocalDestroyEntity(item);
        }
    }
    void RestorePlayer(PlayerBase p)
    {
        if (!p || !p.IsAlive()) return;
        // Restore damage pools synchronously, then protect the player again.
        p.SetAllowDamage(true);
        if (p.GetStomach()) p.GetStomach().ClearContents();
        if (p.GetModifiersManager()) p.GetModifiersManager().ResetAll();
        if (p.GetBleedingManagerServer()) p.GetBleedingManagerServer().RemoveAllSources();
        if (p.GetPlayerStats())
        {
            int bloodType=p.GetStatBloodType().Get();
            p.GetPlayerStats().ResetAllStats();
            p.GetStatBloodType().Set(bloodType);
        }
        p.RemoveAllAgents();
        if (p.GetBrokenLegs()!=eBrokenLegs.NO_BROKEN_LEGS) p.SetBrokenLegs(eBrokenLegs.NO_BROKEN_LEGS);
        // Flush pending shock before applying and sending the restored value.
        if (p.m_ShockHandler) p.m_ShockHandler.CheckValue(true);
        DamageSystem.ResetAllZones(p);
        p.SetHealthMax("","Health");
        p.SetHealthMax("","Blood");
        p.SetHealthMax("","Shock");
        p.SetAllowDamage(false);
        p.m_CurrentShock=p.GetHealth("","Shock");
        DayZPlayerSyncJunctures.SendShock(p,p.m_CurrentShock);
        p.GetStatWater().Set(p.GetStatWater().GetMax());
        p.GetStatEnergy().Set(p.GetStatEnergy().GetMax());
        if (p.GetStaminaHandler()) p.GetStaminaHandler().SetStamina(CfgGameplayHandler.GetStaminaMax());
        if (p.IsUnconscious()) DayZPlayerSyncJunctures.SendPlayerUnconsciousness(p,false);
        PluginLifespan lifespan=PluginLifespan.Cast(GetPlugin(PluginLifespan));
        if (lifespan) lifespan.UpdateBloodyHandsVisibilityEx(p,eBloodyHandsTypes.CLEAN);
        if (p.GetArrowManager()) p.GetArrowManager().ClearArrows();
        p.SetSynchDirty();
    }
    EntityAI OptionalAttach(EntityAI parent,string name)
    {
        if (name=="" || !parent) return null;
        if (HasItem(name))
        {
            EntityAI result=parent.GetInventory().CreateAttachment(name);
            if (result) return result;
        }
        Print("[TVT-PRESET] optional attachment skipped " + name + " on " + parent.GetType());
        return null;
    }
    EntityAI FirstOptionalAttachment(EntityAI parent,array<string> candidates)
    {
        if (!candidates) return null;
        foreach (string candidate:candidates)
        {
            EntityAI item=OptionalAttach(parent,candidate);
            if (item) return item;
        }
        return null;
    }
    Weapon_Base BuildPresetWeapon(PlayerBase p,BTPresetWeapon spec,bool compactMags)
    {
        Weapon_Base w=Weapon_Base.Cast(Attach(p,spec.gun));
        if (!w)
        {
            kitBuildOK=false;
            Print("[TVT-PRESET] FAILED weapon " + spec.gun);
            return null;
        }
        foreach (string part:spec.parts)
            Attach(w,part);
        if (!kitBuildOK) return w;
        // Stock, handguard, receiver and rail parts must be tried before optics.
        foreach (string extra:spec.extras)
            OptionalAttach(w,extra);
        EntityAI optic=FirstOptionalAttachment(w,spec.optics);
        if (!optic)
        {
            kitBuildOK=false;
            Print("[TVT-PRESET] FAILED all optics for " + spec.gun);
            return w;
        }
        if (spec.opticBattery) OptionalAttach(optic,"Battery9V");
        if (spec.muzzles && spec.muzzles.Count()>0)
        {
            EntityAI muzzle=FirstOptionalAttachment(w,spec.muzzles);
            if (muzzle) Print("[TVT-PRESET] suppressor "+muzzle.GetType()+" on "+spec.gun);
            else
            {
                Print("[TVT-PRESET] no compatible suppressor on "+spec.gun);
                if (spec.gun=="TF_PKP" || spec.gun=="TF_SWORD_Mk18_Mjolnir")
                    p.MessageStatus("Глушитель для "+spec.gun+" не принят текущим TF. См. лог.");
                muzzle=FirstOptionalAttachment(w,spec.muzzleFallbacks);
                if (muzzle) Print("[TVT-PRESET] non-suppressor muzzle fallback "+muzzle.GetType()+" on "+spec.gun);
            }
        }
        bool detachable=spec.magazine!="";
        if (spec.autoMagazine && w.GetMagazineTypeCount(0)>0) detachable=true;
        if (!detachable)
        {
            if (spec.ammo=="" || !w.SpawnAmmo(spec.ammo) || w.GetInternalMagazineCartridgeCount(0)<=0)
            {
                kitBuildOK=false;
                Print("[TVT-PRESET] FAILED internal ammunition " + spec.gun);
            }
        }
        else
        {
            array<string> candidates=new array<string>;
            CollectMagazines(spec,candidates);
            if (compactMags)
            {
                // Storage fallback: try the original magazine first, then smaller candidates.
                array<string> compact=new array<string>;
                if (candidates.Find(spec.magazine)>=0) compact.Insert(spec.magazine);
                for (int c = candidates.Count() - 1; c >= 0; c--)
                {
                    if (compact.Find(candidates.Get(c))<0) compact.Insert(candidates.Get(c));
                }
                candidates.Clear();
                foreach (string compactType:compact) candidates.Insert(compactType);
            }
            Magazine loaded;
            foreach (string magType:candidates)
            {
                // Spawn the exact known class. No random or native max-capacity selection.
                loaded=w.SpawnAttachedMagazine(magType);
                if (loaded && w.GetMagazine(0)==loaded) break;
                if (w.GetMagazine(0))
                {
                    loaded=w.GetMagazine(0);
                    break;
                }
                loaded=null;
                Print("[TVT-PRESET] rejected magazine "+magType+" for "+spec.gun);
            }
            if (!loaded || w.GetMagazine(0)!=loaded)
            {
                kitBuildOK=false;
                Print("[TVT-PRESET] FAILED all magazines for "+spec.gun);
            }
            else
            {
                loaded.ServerSetAmmoCount(loaded.GetAmmoMax());
                Print("[TVT-PRESET] magazine "+loaded.GetType()+" capacity="+loaded.GetAmmoMax()+" for "+spec.gun);
            }
        }
        return w;
    }
    string LooseAmmoForMagazine(Magazine loaded,string wanted)
    {
        string path="CfgMagazines "+loaded.GetType();
        string bullet;
        GetGame().ConfigGetText(path+" ammo",bullet);
        array<string> piles=new array<string>;
        if (GetGame().ConfigIsExisting(path+" ammoItems")) GetGame().ConfigGetTextArray(path+" ammoItems",piles);
        // Prefer the configured ammo only when the installed magazine accepts it.
        if (PublicMagazine(wanted))
        {
            string wantedBullet;
            GetGame().ConfigGetText("CfgMagazines "+wanted+" ammo",wantedBullet);
            if (piles.Find(wanted)>=0 || (bullet!="" && wantedBullet==bullet)) return wanted;
        }
        // Derive the loose round class from the actually loaded magazine (Mjolnir included).
        if (bullet!="" && GetGame().ConfigIsExisting("CfgAmmo "+bullet+" spawnPileType"))
        {
            string pile;
            GetGame().ConfigGetText("CfgAmmo "+bullet+" spawnPileType",pile);
            if (PublicMagazine(pile)) return pile;
        }
        foreach (string candidate:piles)
            if (PublicMagazine(candidate)) return candidate;
        return "";
    }
    void GiveWeaponSupplies(PlayerBase p,Weapon_Base weapon,BTPresetWeapon spec,bool primary,bool compactMags)
    {
        if (!weapon || !spec) return;
        Magazine loaded=weapon.GetMagazine(0);
        string ammo=spec.ammo;
        if (loaded)
        {
            int count=spec.extraMags;
            if (primary)
            {
                count=cfg.spareMags;
                // Keep bulky high-capacity magazines/boxes from displacing the medical kit.
                if (loaded.GetAmmoMax()>=40 && count>4) count=4;
                if (loaded.GetAmmoMax()>=75 && count>2) count=2;
                if (spec.spareMags>0) count=spec.spareMags;
            }
            if (compactMags && count>3) count=3;
            for (int i=0;i<count;i++) GiveFullMagazine(p,loaded.GetType());
            ammo=LooseAmmoForMagazine(loaded,spec.ammo);
            Print("[TVT-PRESET] reserve "+count+" x "+loaded.GetType()+" ammo="+ammo);
        }
        if (ammo!="" && HasClass("CfgMagazines",ammo))
        {
            for (int j=0;j<cfg.ammoSets;j++) GiveFullMagazine(p,ammo);
        }
        else Print("[TVT-PRESET] no confirmed loose ammo class for "+spec.gun+"; full spare magazines supplied");
    }
    void GiveFullMagazine(PlayerBase p,string name)
    {
        Magazine mag=Magazine.Cast(Give(p,name));
        if (!mag)
        {
            kitBuildOK=false;
            Print("[TVT-PRESET] FAILED ammo/magazine " + name);
            return;
        }
        mag.ServerSetAmmoCount(mag.GetAmmoMax());
    }
    bool Kit(PlayerBase p,int team,int index,bool largeBag,bool compactMags)
    {
        kitBuildOK=true;
        kitCargoFailed=false;
        array<ref BTPreset> list=PresetList(team);
        if (index<0 || index>=list.Count()) return false;
        BTPreset spec=list.Get(index);
        if (!spec || !spec.available) return false;
        Attach(p,spec.jacket);
        Attach(p,spec.pants);
        EntityAI helmet=Attach(p,spec.helmet);
        OptionalAttach(helmet,spec.helmetCover);
        EntityAI vest=Attach(p,spec.vest);
        OptionalAttach(vest,spec.vestPouch);
        string bag=spec.backpack;
        if (largeBag) bag=CargoFallback(team);
        Attach(p,bag);
        Attach(p,spec.gloves);
        Attach(p,spec.boots);
        if (team==0) Attach(p,"Armband_Red");
        else Attach(p,"Armband_Blue");
        if (!kitBuildOK) return false;
        Weapon_Base rifle=BuildPresetWeapon(p,spec.rifle,compactMags);
        if (!kitBuildOK) return false;
        Weapon_Base sniper;
        if (!spec.singleWeapon)
        {
            sniper=BuildPresetWeapon(p,spec.sniper,compactMags);
            if (!sniper || !kitBuildOK) return false;
        }
        if (!rifle || !kitBuildOK) return false;
        // Medical supplies are mandatory and placed before the ammunition.
        // A ready-to-use IV kit, full bandages, medication and splint are vanilla.
        EntityAI bandage;
        foreach (BTPresetSupply med:presets.medical)
        {
            for (int m=0;m<med.count;m++)
            {
                EntityAI item=Give(p,med.className);
                ItemBase usable=ItemBase.Cast(item);
                if (usable && usable.HasQuantity()) usable.SetQuantity(usable.GetQuantityMax());
                if (item && med.className=="BandageDressing" && !bandage) bandage=item;
            }
        }
        Give(p,"ChernarusMap");
        GiveWeaponSupplies(p,rifle,spec.rifle,true,compactMags);
        if (sniper) GiveWeaponSupplies(p,sniper,spec.sniper,false,compactMags);
        if (!kitBuildOK) return false;
        p.SetQuickBarEntityShortcut(rifle,0);
        string secondary="-";
        if (sniper)
        {
            p.SetQuickBarEntityShortcut(sniper,1);
            secondary=sniper.GetType();
        }
        if (bandage) p.SetQuickBarEntityShortcut(bandage,2);
        TrackKit(p);
        Print("[TVT-PRESET] issued " + spec.name + " team=" + team + " rifle=" + rifle.GetType() + " sniper=" + secondary + " bag=" + bag);
        p.MessageStatus("Пресет: " + spec.name + " | !bt presets / !bt preset N");
        return true;
    }
    override void StartingEquipSetup(PlayerBase player, bool clothesChosen)
    {
        player.BT_SpawnTimeMs=GetGame().GetTime();
        WaitHere(player,false);
    }
    override void InvokeOnConnect(PlayerBase player, PlayerIdentity identity)
    {
        super.InvokeOnConnect(player,identity);
        if (!player) return;
        player.BT_Offline = false;
        if (player.IsAlive()) WaitHere(player);
    }
    override void OnClientDisconnectedEvent(PlayerIdentity identity, PlayerBase player, int logoutTime, bool authFailed)
    {
        if (player)
        {
            player.BT_Offline = true;
            if (identity) { active.Remove(identity.GetId()); kitTickets.Remove(identity.GetId()); }
        }
        super.OnClientDisconnectedEvent(identity,player,logoutTime,authFailed);
    }
    override void OnClientReconnectEvent(PlayerIdentity identity, PlayerBase player)
    {
        super.OnClientReconnectEvent(identity,player);
        if (!player) return;
        player.BT_Offline = false;
        if (identity) { active.Remove(identity.GetId()); kitTickets.Remove(identity.GetId()); }
        if (player.IsAlive()) WaitHere(player);
    }
    void WaitHere(PlayerBase p, bool restore=true)
    {
        if (stopping || stopAnnounced || !p || !p.IsAlive()) return;
        p.SetAllowDamage(false);
        if (restore && !p.BT_AtLobby) RestorePlayer(p);
        if (restore && CanChangeKit(p) && HasKit(p)) ClearKit(p);
        vector loc = cfg.lobby;
        loc[1] = GetGame().SurfaceY(loc[0],loc[2]);
        if (!p.BT_AtLobby || vector.Distance(loc,p.GetPosition()) > 14)
        {
            int col = lobbySlot % 5;
            loc[0] = loc[0] + (col - 2) * 2.5;
            int row = lobbySlot / 5;
            loc[2] = loc[2] + (row - 1) * 2.5;
            lobbySlot = (lobbySlot + 1) % 20;
            loc[1] = GetGame().SurfaceY(loc[0],loc[2]) + 0.2;
            p.SetPosition(loc);
        }
        p.BT_AtLobby = true;
        p.BT_Warning=0;
        p.BT_OutsideEnd=0;
    }
    void Deploy(PlayerBase p, string uid)
    {
        p.BT_AtLobby=false;
        p.BT_Warning=0;
        p.BT_OutsideEnd=0;
        RestorePlayer(p);
        BTPendingKit ticket=new BTPendingKit;
        ticket.respawn=awaitingRespawn.Find(uid)>=0;
        ticket.due=GetGame().GetTime()+1000;
        if (ticket.respawn) ticket.due=GetGame().GetTime();
        p.MessageStatus("Подготовка пресета: опусти оружие и закончи текущее действие.");
        kitTickets.Set(uid,ticket);
    }
    bool AdvanceKit(PlayerBase p,string uid,int team)
    {
        if (!kitTickets.Contains(uid)) return true;
        BTPendingKit ticket=kitTickets.Get(uid);
        int ms=GetGame().GetTime();
        if (ms<ticket.due) return false;
        if (ticket.phase==3)
        {
            RestorePlayer(p);
            p.SetAllowDamage(live);
            kitTickets.Remove(uid);
            int respawnIndex=awaitingRespawn.Find(uid);
            if (respawnIndex>=0) awaitingRespawn.RemoveOrdered(respawnIndex);
            Print("[TVT-SYNC] kit ready team="+team+" roots="+p.GetInventory().AttachmentCount()+" health="+p.GetHealth("","Health")+" blood="+p.GetHealth("","Blood")+" shock="+p.GetHealth("","Shock"));
            return true;
        }
        if (!CanChangeKit(p)) return false;
        if (ticket.phase==0)
        {
            // Wait for reload/action/inventory FSM to be idle; clear exactly once.
            if (HasKit(p)) ClearKit(p);
            ticket.phase=1;
            ticket.due=ms+1000;
            if (!ticket.respawn || HasKit(p)) return false;
        }
        if (ticket.phase==1)
        {
            if (HasKit(p))
            {
                // In-flight inventory changes must settle before issuing anything.
                ticket.phase=0;
                ticket.due=ms+1000;
                return false;
            }
            p.SetPosition(Spot((team+rounds)%2,p.BT_Slot));
            ticket.phase=2;
            ticket.due=ms+2000;
            if (ticket.respawn && p.BT_SpawnTimeMs>0)
            {
                ticket.due=Math.Max(ms+1000,p.BT_SpawnTimeMs+3000);
                GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(IssueRespawnKit,ticket.due - ms,false,uid,p.BT_SpawnTimeMs);
            }
            return false;
        }
        if (!live && !ticket.respawn)
        {
            vector anchor=Spot((team+rounds)%2,p.BT_Slot);
            if (vector.Distance(anchor,p.GetPosition())>12)
            {
                p.SetPosition(anchor);
                ticket.due=ms+2000;
                return false;
            }
            if (!deadline || ms/1000<deadline) return false;
        }
        if (HasKit(p))
        {
            ticket.phase=0;
            ticket.due=ms+1000;
            return false;
        }
        array<ref BTPreset> list=PresetList(team);
        if (ticket.presetIndex<0)
        {
            ticket.presetIndex=PickPreset(p,team);
            string preferredBagKey=uid+"_"+team.ToString()+"_"+ticket.presetIndex.ToString();
            if (largerBagNeeded.Contains(preferredBagKey)) ticket.largeBag=largerBagNeeded.Get(preferredBagKey);
            if (compactMagsNeeded.Contains(preferredBagKey)) ticket.compactMags=compactMagsNeeded.Get(preferredBagKey);
        }
        if (!list.Get(ticket.presetIndex) || !list.Get(ticket.presetIndex).available) ticket.presetIndex=0;
        if (!Kit(p,team,ticket.presetIndex,ticket.largeBag,ticket.compactMags))
        {
            if (kitCargoFailed && !ticket.largeBag)
            {
                ticket.largeBag=true;
                ticket.phase=0;
                ticket.due=ms+1000;
                Print("[TVT-PRESET] cargo capacity fallback; retry with larger bag");
                p.MessageStatus("Не хватило места: повторная выдача с увеличенным рюкзаком.");
                return false;
            }
            if (kitCargoFailed && !ticket.compactMags)
            {
                ticket.compactMags=true;
                ticket.phase=0;
                ticket.due=ms+1000;
                Print("[TVT-PRESET] cargo capacity fallback; retry with compact magazines");
                p.MessageStatus("Медицина остаётся. Повторная выдача с компактными магазинами.");
                return false;
            }
            if (ticket.presetIndex!=0)
            {
                BTPreset failed=list.Get(ticket.presetIndex);
                if (failed) failed.available=false;
                Print("[TVT-PRESET] alternative kit failed; baseline retry team=" + team + " index=" + ticket.presetIndex);
                ticket.presetIndex=0;
                ticket.phase=0;
                ticket.due=ms+1000;
                p.MessageStatus("Этот комплект несовместим с модом. Выдаётся базовый пресет команды.");
                return false;
            }
            Print("[TVT-SYNC] baseline kit incomplete; see FAILED lines. Return to lobby and retry with !bt hold / resume.");
            p.MessageStatus("Ошибка выдачи пресета. Сообщи администратору.");
            // No partially equipped/invulnerable players in a competitive round.
            paused=true;
            live=false;
            roundFlag.BT_SetCaptureOpen(false);
            practice=false;
            deadline=0;
            active.Clear();
            kitTickets.Clear();
            participated.Clear();
            return false;
        }
        issuedPreset.Set(uid,ticket.presetIndex);
        string bagKey=uid+"_"+team.ToString()+"_"+ticket.presetIndex.ToString();
        largerBagNeeded.Set(bagKey,ticket.largeBag);
        compactMagsNeeded.Set(bagKey,ticket.compactMags);
        p.SetSynchDirty();
        ticket.phase=3;
        ticket.due=ms+2000;
        return false;
    }
    void IssueRespawnKit(string uid, int spawnTimeMs)
    {
        if (stopping || stopAnnounced || restartExitAt || paused || !kitTickets.Contains(uid) || !active.Contains(uid)) return;
        PlayerBase player=active.Get(uid);
        if (!player || player.BT_SpawnTimeMs!=spawnTimeMs || !player.IsAlive() || player.BT_Offline || !player.GetIdentity()) return;
        BTPendingKit ticket=kitTickets.Get(uid);
        if (!ticket.respawn || ticket.phase!=2) return;
        int team=TeamOf(player);
        if (team) AdvanceKit(player,uid,team - 1);
    }
    void PrepareNextRound()
    {
        // Restore all living players (including every surviving winner) immediately.
        // Assigned participants go directly to the next staging area, not lobby and back.
        foreach (Man person: online)
        {
            PlayerBase p=PlayerBase.Cast(person);
            if (!p || !p.IsAlive() || !p.GetIdentity()) continue;
            if (TeamOf(p)) RestorePlayer(p);
            else WaitHere(p);
        }
        ScheduleCleanup();
        active.Clear();
        kitTickets.Clear();
    }
    void Say(string msg)
    {
        Print("[TVT] " + msg);
        foreach (Man person: online)
        {
            PlayerBase client = PlayerBase.Cast(person);
            if (client && client.GetIdentity()) client.MessageStatus(msg);
        }
    }
    // Only the server writes sides. It outlives player objects and matches.
    bool Enroll(string uid, int choice)
    {
        if (uid == "" || (choice != 1 && choice != 2) || sides.Contains(uid)) return false;
        sides.Set(uid,choice);
        return true;
    }
    bool ReadyForRound(int red, int blue, int now)
    {
        if (red + blue == 0)
        {
            if (deadline) ScheduleCleanup();
            deadline=0;
            return false;
        }
        if (!deadline)
        {
            deadline=now+cfg.breakSeconds;
            Say("До старта " + cfg.breakSeconds + " сек.");
        }
        return now >= deadline && kitTickets.Count()==0;
    }
    int TeamOf(PlayerBase p)
    {
        string uid = p.GetIdentity().GetId();
        if (!sides.Contains(uid)) return 0;
        return sides.Get(uid);
    }
    int FreeSlot(int team)
    {
        int idx=0;
        while (idx < 20)
        {
            bool taken=false;
            foreach (string key, PlayerBase other: active)
            {
                if (other && sides.Get(key)==team && other.BT_Slot==idx)
                {
                    taken=true;
                    break;
                }
            }
            if (!taken) return idx;
            idx++;
        }
        return idx;
    }
    bool Stage(PlayerBase client, string uid, int team)
    {
        if (!active.Contains(uid) || active.Get(uid)!=client)
        {
            active.Remove(uid);
            kitTickets.Remove(uid);
            client.BT_Slot=FreeSlot(team);
            if (client.BT_Slot>=20) return false;
            active.Set(uid,client);
            Deploy(client,uid);
            Print("[TVT] staging team " + team + " slot " + client.BT_Slot);
        }
        return AdvanceKit(client,uid,team - 1);
    }
    void StartRound(int now, int red, int blue)
    {
        practice = red == 0 || blue == 0;
        participated.Clear();
        foreach (string key, PlayerBase client: active)
        {
            if (!client) continue;
            participated.Insert(key);
            client.SetAllowDamage(true);
        }
        live=true;
        roundFlag.BT_SetCaptureOpen(!practice);
        deadline=now+cfg.roundSeconds;
        bannerUntil=0;
        if (practice) Say("Тренировка без очков. Ждём соперников.");
        else Say("Старт!  Красные " + redWins + " : " + blueWins + " Синие");
    }
    void StopPractice()
    {
        practice=false;
        live=false;
        roundFlag.BT_SetCaptureOpen(false);
        deadline=0;
        PrepareNextRound();
    }
    void OnRoundFlagCaptured(PDRS_RoundFlag flag, PlayerBase player)
    {
        if (!live || practice || paused || !flag || flag!=roundFlag || !flag.BT_CaptureOpen) return;
        if (!player || !player.IsAlive() || player.IsUnconscious() || player.BT_Offline || !player.GetIdentity()) return;
        string uid=player.GetIdentity().GetId();
        if (!active.Contains(uid) || active.Get(uid)!=player || kitTickets.Contains(uid)) return;
        int now=GetGame().GetTime()/1000;
        int winner=TeamOf(player);
        if (!winner || now>=deadline || vector.Distance(flag.GetPosition(),player.GetPosition())>3) return;
        flag.AnimateFlagEx(0,player);
        FinishRound(winner,now);
    }
    void FinishRound(int winner, int now)
    {
        if (!live || practice) return;
        string result="НИЧЬЯ";
        if (winner==1)
        {
            redWins++;
            result="ПОБЕДА КРАСНЫХ";
        }
        else if (winner==2)
        {
            blueWins++;
            result="ПОБЕДА СИНИХ";
        }
        string reason="Время вышло";
        if (winner) reason="Флаг поднят";
        ScoreRound(winner);
        rounds++;
        bool finalWin = redWins >= cfg.wins || blueWins >= cfg.wins;
        string heading="РАУНД " + rounds + "   /   " + result;
        if (finalWin) heading="МАТЧ   /   " + result;
        string details=reason + "    •    Счёт " + redWins + " : " + blueWins;
        // Only fixed server labels enter this payload. Player names travel separately.
        banner=winner.ToString() + "|" + heading + "|" + details;
        bannerUntil=now+12;
        Print("[TVT] " + banner);
        live=false;
        roundFlag.BT_SetCaptureOpen(false);
        deadline=0;
        PrepareNextRound();
        if (finalWin)
        {
            redWins=0;
            blueWins=0;
            rounds=0;
        }
        pendingFlagSite=rounds%flagSites.Count();
    }
    string Clock(int seconds)
    {
        int mins = seconds / 60;
        int secs = seconds % 60;
        return mins.ToStringLen(2) + ":" + secs.ToStringLen(2);
    }
    int SecondsUntilRestart()
    {
        int hour, minute, second;
        GetHourMinuteSecondUTC(hour,minute,second);
        // 20:00 MSK is 17:00 UTC. The schedule repeats every two hours.
        return 7200 - (((hour+7)%2)*3600 + minute*60 + second);
    }
    bool CheckScheduledRestart(int now)
    {
        if (now<restartAt || (live && !practice)) return false;
        if (!restartExitAt)
        {
            restartExitAt=now+10;
            live=false;
            practice=false;
            roundFlag.BT_SetCaptureOpen(false);
            Say("Плановый рестарт сервера через 10 секунд.");
        }
        if (now<restartExitAt) return true;
        FileHandle marker=OpenFile("$profile:tvt.restart",FileMode.WRITE);
        if (!marker)
        {
            Print("[TVT] Cannot write scheduled restart marker; retrying");
            restartExitAt=now+5;
            return true;
        }
        FPrintln(marker,"scheduled");
        CloseFile(marker);
        foreach (Man person:online)
        {
            PlayerBase player=PlayerBase.Cast(person);
            if (player && player.IsAlive() && player.GetIdentity() && !player.BT_Offline) player.Save();
        }
        Print("[TVT] Scheduled restart at the round boundary");
        StopTVT();
        GetGame().RequestExit(0);
        return true;
    }
    void Tick()
    {
        if (stopping) return;
        if (!signalled)
        {
            FileHandle f = OpenFile("$profile:tvt.ready", FileMode.WRITE);
            if (f)
            {
                FPrintln(f,"ready");
                CloseFile(f);
                signalled=true;
            }
        }
        int now = GetGame().GetTime()/1000;
        online.Clear();
        GetGame().GetPlayers(online);
        if (FileExist("$profile:tvt.stop"))
        {
            if (!stopAnnounced)
            {
                stopAnnounced=true;
                roundFlag.BT_SetCaptureOpen(false);
                Print("[TVT] shutdown requested; waiting for all players to disconnect");
                Say("Сервер будет остановлен. Выйдите из игры для сохранения.");
            }
            bool connected=false;
            foreach (Man body: online)
            {
                PlayerBase leaving=PlayerBase.Cast(body);
                if (!leaving || !leaving.GetIdentity() || leaving.BT_Offline || leaving.IsPlayerDisconnected()) continue;
                connected=true;
                if (leaving.IsAlive()) leaving.SetAllowDamage(false);
            }
            if (!connected)
            {
                if (emptySince<0) emptySince=now;
                if (now-emptySince>=20)
                {
                    DeleteFile("$profile:tvt.stop");
                    StopTVT();
                    GetGame().RequestExit(0);
                    return;
                }
            }
            else emptySince=-1;
            // No new rounds, kit mutations, or timers during a requested shutdown.
            live=false;
            practice=false;
            SaveBook();
            return;
        }
        if (CheckScheduledRestart(now)) return;
        if (pendingFlagSite>=0)
        {
            if (!PlaceRoundFlag(pendingFlagSite))
                Print("[TVT] Could not move the flag; keeping the previous site for this round");
            pendingFlagSite=-1;
        }
        int red=0;
        int blue=0;
        string redList = "";
        string blueList = "";
        int last = online.Count() - 1;
        for (int i = last; i >= 0; i--)
        {
            PlayerBase p = PlayerBase.Cast(online[i]);
            if (!p || !p.GetIdentity() || !p.IsAlive() || p.BT_Offline || p.IsPlayerDisconnected())
            {
                online.Remove(i);
                continue;
            }
            string uid = p.GetIdentity().GetId();
            if (uid == "")
            {
                online.Remove(i);
                continue;
            }
            p.GetStatWater().Set(p.GetStatWater().GetMax());
            p.GetStatEnergy().Set(p.GetStatEnergy().GetMax());
            Register(p,uid,p.GetIdentity().GetName());
            int side = TeamOf(p);
            if (side == 1) redList += p.GetIdentity().GetName() + "\n";
            if (side == 2) blueList += p.GetIdentity().GetName() + "\n";
            if (!side || paused) WaitHere(p);
        }
        // A solo session never awards points or changes match sides.
        if (practice && now >= deadline)
            StopPractice();
        for (int j=active.Count() - 1; j >= 0; j--)
        {
            PlayerBase joined=active.GetElement(j);
            if (!joined || online.Find(joined) < 0)
            {
                kitTickets.Remove(active.GetKey(j));
                active.RemoveElement(j);
            }
        }
        foreach (Man candidate: online)
        {
            PlayerBase client=PlayerBase.Cast(candidate);
            int chosen=TeamOf(client);
            if (!chosen || paused) continue;
            string key=client.GetIdentity().GetId();
            if (!live)
            {
                Stage(client,key,chosen);
                if (paused) break;
                // Staged players count for the warmup timer; start waits for all kits.
                if (!active.Contains(key)) continue;
            }
            else
            {
                if (!active.Contains(key) || active.Get(key)!=client)
                {
                    if (awaitingRespawn.Find(key)<0 && (!practice || participated.Find(key)>=0))
                    {
                        WaitHere(client);
                        continue;
                    }
                }
                if (kitTickets.Contains(key) || !active.Contains(key) || active.Get(key)!=client)
                {
                    if (!Stage(client,key,chosen)) continue;
                    if (participated.Find(key)<0) participated.Insert(key);
                }
                if (!CheckZone(client,now)) continue;
            }
            if (chosen==1) red++;
            if (chosen==2) blue++;
        }
        if (paused) { red=0; blue=0; }
        else if (live)
        {
            if (practice && red && blue)
            {
                practice=false;
                roundFlag.BT_SetCaptureOpen(true);
                Say("Соперник в игре! До конца " + Clock(deadline-now));
            }
            if (!practice && now>=deadline) FinishRound(0,now);
        }
        else if (ReadyForRound(red,blue,now)) StartRound(now,red,blue);
        int left=0;
        if (deadline > now) left=deadline-now;
        string resultText="";
        if (now < bannerUntil) resultText=banner;
        int number=rounds+1;
        string phase="ОЖИДАНИЕ";
        if (paused) phase="ПАУЗА";
        else if (practice) phase="ТРЕНИРОВКА";
        else if (live) phase="РАУНД " + number;
        else if (deadline && now>=deadline && kitTickets.Count()>0) phase="ПОДГОТОВКА ПРЕСЕТОВ";
        else if (deadline) phase="РАЗМИНКА  /  " + number;
        else if (resultText!="") phase="ИТОГ";
        if (now >= nextSave) { SaveBook(); nextSave=now+15; }
        foreach (Man member: online)
        {
            PlayerBase who = PlayerBase.Cast(member);
            int team = TeamOf(who);
            string status=phase;
            if (live && team && who.BT_AtLobby) status="ЛОББИ  /  " + number;
            if (team && kitTickets.Contains(who.BT_UID) && (live || (deadline && now>=deadline))) status="ПОДГОТОВКА ПРЕСЕТА";
            if (!team)
            {
                if (live && !practice) status="Вход со следующего раунда. Осталось " + Clock(left);
                else if (practice) status="Вход в текущий раунд. Осталось " + Clock(left);
                else if (deadline) status="Общая разминка. До старта " + Clock(left);
                else status="Выбери команду для старта";
            }
            string r = "";
            string b = "";
            if (!team)
            {
                r=redList;
                b=blueList;
            }
            BTRecord rec=Record(who.BT_UID);
            string summary="Убийства " + rec.kills + "    /    Смерти " + rec.deaths + "    /    Победы " + rec.wins;
            auto extra=new Param2<int,string>(who.BT_Warning,summary);
            GetGame().RPCSingleParam(who,PlayerBase.BT_INFO,extra,true,who.GetIdentity());
            GetGame().RPCSingleParam(who,PlayerBase.BT_RESTART,new Param1<int>(Math.Max(0,restartAt - now)),true,who.GetIdentity());
            if (now >= who.BT_NextMap)
            {
                ScriptRPC zoneRpc=new ScriptRPC();
                zoneRpc.Write(cfg.zone);
                zoneRpc.Write(roundFlag.GetPosition());
                zoneRpc.Send(who,PlayerBase.BT_MAP,true,who.GetIdentity());
                who.BT_NextMap=now+15;
            }
            auto packet = new Param8<int,string,string,string,int,int,int,string>(team,r,b,status,redWins,blueWins,left,resultText);
            GetGame().RPCSingleParam(who,PlayerBase.BT_STATE,packet,true,who.GetIdentity());
        }
    }
}
Mission CreateCustomMission(string path){return new PDRSMission();}
