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
    ref array<string> guns;
}
class PDRSMission: MissionServer
{
    ref PDRSRules cfg = new PDRSRules;
    ref map<string, PlayerBase> active = new map<string, PlayerBase>;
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
    ref array<PlayerBase> bodies = new array<PlayerBase>;
    ref array<string> seats = new array<string>;
    bool paused, badStats, dirty;
    int nextSave;
    void InitTools()
    {
        string err;
        if (FileExist("$profile:BT_stats.json") && !JsonFileLoader<BTBook>.LoadFile("$profile:BT_stats.json",book,err))
        {
            Print("[TVT] Stats read failed: " + err);
            badStats=true;
            book=new BTBook;
        }
        if (!book.rows) {book=new BTBook; badStats=true;}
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
        if (!dirty || badStats) return;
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
        if (bodies.Find(victim)<0) bodies.Insert(victim);
        if (!active.Contains(uid) || active.Get(uid)!=victim) return;
        active.Remove(uid);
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
            if (item && item!=p && !item.IsMan() && issued.Find(item)<0) issued.Insert(item);
    }
    void Sweep(array<EntityAI> dropped, array<PlayerBase> expired)
    {
        int removed=0;
        foreach (EntityAI item:dropped)
        {
            if (!item || item.IsMan() || item.GetHierarchyParent()) continue;
            GetGame().ObjectDelete(item);
            removed++;
        }
        dropped.Clear();
        int corpses=0;
        foreach (PlayerBase dead: expired)
        {
            if (!dead || dead.IsAlive()) continue;
            GetGame().ObjectDelete(dead);
            corpses++;
        }
        expired.Clear();
        Print("[TVT] cleanup: items " + removed + " bodies " + corpses);
    }
    void ScheduleCleanup()
    {
        // Detach this round's lists immediately. Allow time for the death screen.
        ref array<EntityAI> oldItems = issued;
        ref array<PlayerBase> oldBodies = bodies;
        issued = new array<EntityAI>;
        bodies = new array<PlayerBase>;
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(Sweep,12000,false,oldItems,oldBodies);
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
        if (op=="help") return "!bt stats / top / pos / zone / id / status / admin";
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
            if (badStats || dirty) return "Ошибка сохранения. Проверь script.log";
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
            Sweep(issued,bodies);
            return "Убраны оставшиеся отслеживаемые предметы и тела";
        }
        if (op=="restart" || op=="reset" || op=="hold")
        {
            paused=op=="hold";
            live=false;
            practice=false;
            deadline=0;
            bannerUntil=0;
            active.Clear();
            participated.Clear();
            foreach (Man body: online)
            {
                PlayerBase p=PlayerBase.Cast(body);
                if (p && p.IsAlive()) WaitHere(p);
            }
            if (paused) Sweep(issued,bodies);
            else ScheduleCleanup();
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

        Print("[TVT] 0.5 join handler registered");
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
        InitTools();
        GetDayZGame().Event_OnRPC.Insert(BT_OnJoin);
        Print("[TVT] Tactical Flava team kits");
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(Tick,1000,true);
    }
    override void OnMissionFinish()
    {
        GetDayZGame().Event_OnRPC.Remove(BT_OnJoin);
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(Tick);
        PlayerBase.BT_Death.Remove(BT_Killed);
        SaveBook();
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(IssueAfterMove);
        super.OnMissionFinish();
    }
    void BT_OnJoin(PlayerIdentity sender, Object target, int rpcType, ParamsReadContext ctx)
    {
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
                if (Math.AbsFloat(GetGame().SurfaceY(v[0]+x,v[2]+z)-v[1]) > 0.28) return false;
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
    EntityAI Attach(EntityAI parent, string name)
    {
        if (!parent) return null;
        EntityAI a = parent.GetInventory().CreateAttachment(name);
        if (!a) Print("[TVT] FAILED attachment " + name);
        return a;
    }
    EntityAI Give(PlayerBase p, string name)
    {
        EntityAI item = p.GetInventory().CreateInInventory(name);
        if (!item) Print("[TVT] FAILED cargo " + name);
        return item;
    }
    void ClearKit(PlayerBase p)
    {
        EntityAI held = p.GetHumanInventory().GetEntityInHands();
        if (held) GetGame().ObjectDelete(held);
        int lastSlot = p.GetInventory().AttachmentCount() - 1;
        for (int n = lastSlot; n >= 0; n--)
        {
            EntityAI root = p.GetInventory().GetAttachmentFromIndex(n);
            if (root) GetGame().ObjectDelete(root);
        }
    }
    void Kit(PlayerBase p, int team)
    {
        ClearKit(p);
        string gun="TF_SCAR_L_Black";
        string mag="TF_Mag_M4_STANAG_30Rnd";
        string ammoName="Ammo_556x45";
        if (team==0)
        {
            gun="TF_AN94M";
            mag="TF_Mag_AK74_Plastic30Rnd";
            ammoName="Ammo_545x39";
            Attach(p,"TF_6sh122Jacket_Spring");
            Attach(p,"TF_6sh122Pants_Spring");
            Attach(Attach(p,"TF_6B47Helmet"),"TF_6B47HelmetCover_EMR");
            Attach(p,"TF_6B43Vest_6sh112_EMR");
            Attach(p,"TF_CamelBakBag_EMR");
            Attach(p,"Armband_Red");
        }
        else
        {
            Attach(p,"TF_G3CombatShirt_MC");
            Attach(p,"TF_G3CombatPants_MC");
            Attach(p,"TF_MICH2000Helmet");
            Attach(Attach(p,"TF_PlateCarrierVest_Coyote"),"TF_PlateCarrierPouches_Coyote");
            Attach(p,"TF_CamelBakBag_Tan");
            Attach(p,"Armband_Blue");
        }
        Attach(p,"CombatBoots_Black");
        Weapon_Base w = Weapon_Base.Cast(Attach(p,gun));
        Weapon_Base bolt = Weapon_Base.Cast(Attach(p,"Winchester70"));
        if (!w || !bolt) return;
        Attach(bolt,"HuntingOptic");
        bolt.SpawnAmmo();
        EntityAI optic;
        if(team==0)
        {
            Attach(w,"TF_AN94_PlasticBttstck");
            optic=Attach(w,"TF_PK122_ValdayOptic");
        }
        else
        {
            Attach(w,"TF_SCAR_StndBttstck_Black");
            Attach(w,"TF_SCAR_StndHndgrd");
            optic=Attach(w,"TF_EOTechXPSOpticUp_Black");
        }
        if(optic) Attach(optic,"Battery9V");
        w.SpawnAmmo(mag);
        for (int j=0;j < cfg.spareMags;j++)
        {
            Magazine spare = Magazine.Cast(Give(p,mag));
            if (spare) spare.ServerSetAmmoCount(spare.GetAmmoMax());
        }
        Give(p,"ChernarusMap");
        for (int k=0; k < cfg.ammoSets; k++)
        {
        Magazine primary = Magazine.Cast(Give(p,ammoName));
        if (primary) primary.ServerSetAmmoCount(primary.GetAmmoMax());
        Magazine ammo = Magazine.Cast(Give(p,"Ammo_308Win"));
        if (ammo) ammo.ServerSetAmmoCount(ammo.GetAmmoMax());
        Give(p,"AmmoBox_308Win_20Rnd");
        }
        EntityAI bandage = Give(p,"BandageDressing");
        Give(p,"BandageDressing");
        p.SetQuickBarEntityShortcut(w,0);
        p.SetQuickBarEntityShortcut(bolt,1);
        p.SetQuickBarEntityShortcut(bandage,2);
        TrackKit(p);
        Print("[TVT] kit " + gun + " mag=" + w.GetMagazine(0) + " tundra=" + bolt.GetInternalMagazineCartridgeCount(0));
    }
    override void StartingEquipSetup(PlayerBase player, bool clothesChosen)
    {
        WaitHere(player);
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
            if (identity) active.Remove(identity.GetId());
        }
        super.OnClientDisconnectedEvent(identity,player,logoutTime,authFailed);
    }
    override void OnClientReconnectEvent(PlayerIdentity identity, PlayerBase player)
    {
        super.OnClientReconnectEvent(identity,player);
        if (!player) return;
        player.BT_Offline = false;
        if (identity) active.Remove(identity.GetId());
        if (player.IsAlive()) WaitHere(player);
    }
    void WaitHere(PlayerBase p)
    {
        if (!p || !p.IsAlive()) return;
        p.SetAllowDamage(false);
        if (!p.BT_AtLobby || p.GetInventory().AttachmentCount() > 0 || p.GetHumanInventory().GetEntityInHands())
            ClearKit(p);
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
    ref map<string,int> kitTickets = new map<string,int>;
    int kitSequence;
    void IssueAfterMove(PlayerBase p, string uid, int team, int ticket)
    {
        if (kitTickets.Get(uid)!=ticket) return;
        kitTickets.Remove(uid);
        if (!p || !p.IsAlive() || p.BT_Offline || p.BT_AtLobby || paused) return;
        if (!active.Contains(uid) || active.Get(uid)!=p) return;
        if (!p.GetIdentity() || p.GetIdentity().GetId()!=uid || TeamOf(p)!=team+1) return;
        Kit(p,team);
        p.SetSynchDirty();
        p.SetAllowDamage(live);
        Print("[TVT-SYNC] issued ticket="+ticket+" team="+team+" roots="+p.GetInventory().AttachmentCount());
    }
    void Deploy(PlayerBase p, int team, int idx)
    {
        p.BT_AtLobby = false;
        p.BT_Warning=0;
        p.BT_OutsideEnd=0;
        p.SetAllowDamage(false);
        p.SetHealth("","Health",100);
        p.SetHealth("","Blood",5000);
        p.SetHealth("","Shock",100);
        if (p.GetBleedingManagerServer()) p.GetBleedingManagerServer().RemoveAllSources();
        ClearKit(p);
        p.SetPosition(Spot((team+rounds)%2,idx));
        string uid=p.GetIdentity().GetId();
        kitSequence++;
        kitTickets.Set(uid,kitSequence);
        GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(IssueAfterMove,800,false,p,uid,team,kitSequence);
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
            active.Clear();
            return false;
        }
        if (!deadline)
        {
            deadline=now+cfg.breakSeconds;
            Say("До старта " + cfg.breakSeconds + " сек.");
        }
        return now >= deadline;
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
    void Stage(PlayerBase client, string uid, int team)
    {
        if (!active.Contains(uid) || active.Get(uid)!=client)
        {
            active.Remove(uid);
            client.BT_Slot=FreeSlot(team);
            Deploy(client,team - 1,client.BT_Slot);
            active.Set(uid,client);
            Print("[TVT] deployed team " + team + " slot " + client.BT_Slot);
            return;
        }
        int baseSide = team - 1 + rounds;
        vector anchor = Spot(baseSide%2,client.BT_Slot);
        if (vector.Distance(anchor,client.GetPosition()) > 12) client.SetPosition(anchor);
    }
    void StartRound(int now, int red, int blue)
    {
        practice = red == 0 || blue == 0;
        participated.Clear();
        foreach (string key, PlayerBase client: active)
        {
            if (!client) continue;
            participated.Insert(key);
            int side = sides.Get(key) - 1;
            client.SetPosition(Spot((side+rounds)%2,client.BT_Slot));
            client.SetAllowDamage(!kitTickets.Contains(key));
        }
        live=true;
        deadline=now+cfg.roundSeconds;
        bannerUntil=0;
        if (practice) Say("Тренировка без очков. Ждём соперников.");
        else Say("Старт!  Красные " + redWins + " : " + blueWins + " Синие");
    }
    void StopPractice()
    {
        practice=false;
        live=false;
        deadline=0;
        active.Clear();
        foreach (Man person: online) WaitHere(PlayerBase.Cast(person));
        ScheduleCleanup();
    }
    void FinishRound(int red, int blue, int now)
    {
        if (!live || practice) return;
        int winner=0;
        string result="НИЧЬЯ";
        if (red > blue)
        {
            winner=1;
            redWins++;
            result="ПОБЕДА КРАСНЫХ";
        }
        else if (blue > red)
        {
            winner=2;
            blueWins++;
            result="ПОБЕДА СИНИХ";
        }
        string reason="Время вышло";
        if (!red && !blue) reason="Обе команды выбыли";
        else if (!red) reason="Красные выбыли";
        else if (!blue) reason="Синие выбыли";
        ScoreRound(winner);
        rounds++;
        bool finalWin = redWins >= cfg.wins || blueWins >= cfg.wins;
        string heading="РАУНД " + rounds + "   /   " + result;
        if (finalWin) heading="МАТЧ   /   " + result;
        string details=reason + "    •    В живых " + red + " : " + blue + "    •    Счёт " + redWins + " : " + blueWins;
        // Only fixed server labels enter this payload. Player names travel separately.
        banner=winner.ToString() + "|" + heading + "|" + details;
        bannerUntil=now+12;
        Print("[TVT] " + banner);
        live=false;
        active.Clear();
        deadline=0;
        foreach (Man body: online) WaitHere(PlayerBase.Cast(body));
        ScheduleCleanup();
        if (finalWin)
        {
            redWins=0;
            blueWins=0;
            rounds=0;
        }
    }
    string Clock(int seconds)
    {
        int mins = seconds / 60;
        int secs = seconds % 60;
        return mins.ToStringLen(2) + ":" + secs.ToStringLen(2);
    }
    void Tick()
    {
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
            p.GetStatWater().Set(4000);
            p.GetStatEnergy().Set(4000);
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
            if (!joined || online.Find(joined) < 0) active.RemoveElement(j);
        }
        foreach (Man candidate: online)
        {
            PlayerBase client=PlayerBase.Cast(candidate);
            int chosen=TeamOf(client);
            if (!chosen || paused) continue;
            string key=client.GetIdentity().GetId();
            if (!live) Stage(client,key,chosen);
            else if (!active.Contains(key) || active.Get(key)!=client)
            {
                if (!practice || participated.Find(key) >= 0)
                {
                    WaitHere(client);
                    continue;
                }
                Stage(client,key,chosen);
                participated.Insert(key);
                client.SetAllowDamage(!kitTickets.Contains(key));
            }
            if (live && !CheckZone(client,now)) continue;
            if (chosen==1) red++;
            if (chosen==2) blue++;
        }
        if (live)
        {
            if (practice && red && blue)
            {
                practice=false;
                Say("Соперник в игре! До конца " + Clock(deadline-now));
            }
            if (practice && !red && !blue) StopPractice();
            else if (!practice && (red == 0 || blue == 0 || now >= deadline)) FinishRound(red,blue,now);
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
        else if (deadline) phase="РАЗМИНКА  /  " + number;
        else if (resultText!="") phase="ИТОГ";
        if (now >= nextSave) { SaveBook(); nextSave=now+15; }
        foreach (Man member: online)
        {
            PlayerBase who = PlayerBase.Cast(member);
            int team = TeamOf(who);
            string status=phase;
            if (live && team && who.BT_AtLobby) status="ЛОББИ  /  " + number;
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
            if (now >= who.BT_NextMap)
            {
                ScriptRPC zoneRpc=new ScriptRPC();
                zoneRpc.Write(cfg.zone);
                zoneRpc.Send(who,PlayerBase.BT_MAP,true,who.GetIdentity());
                who.BT_NextMap=now+15;
            }
            auto packet = new Param8<int,string,string,string,int,int,int,string>(team,r,b,status,redWins,blueWins,left,resultText);
            GetGame().RPCSingleParam(who,PlayerBase.BT_STATE,packet,true,who.GetIdentity());
        }
    }
}
Mission CreateCustomMission(string path){return new PDRSMission();}
