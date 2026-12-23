class BTChoiceMenu extends UIScriptedMenu
{
    static const int BT_MENU_ID = 7624103;
    int BT_Seen = -1;
    int BT_Pending;
    int BT_Attempts;
    int BT_RetryAt;
    bool BT_TimedOut;

    void BT_SendChoice()
    {
        BT_Attempts++;
        BT_RetryAt=GetGame().GetTime()+2200;
        BT_Label("Status","Выбор команды  /  Ждём сервер  " + BT_Attempts + " из 3");
        Print("[TVT] send join " + BT_Pending + " attempt " + BT_Attempts);
        ScriptRPC request = new ScriptRPC();
        request.Write(BT_Pending);
        request.Send(null,PlayerBase.BT_JOIN,true);
    }

    override Widget Init()
    {
        layoutRoot=GetGame().GetWorkspace().CreateWidgets("PDRSTeam/gui/Choose.layout");
        return layoutRoot;
    }
    void BT_Label(string key, string value)
    {
        TextWidget field = TextWidget.Cast(layoutRoot.FindAnyWidget(key));
        if (field) field.SetText(value);
    }
    void BT_List(string key, string names)
    {
        array<string> roster = new array<string>;
        names.Split("\n",roster);
        BT_Label(key+"Count",roster.Count().ToString());
        for (int i=0;i<10;i++)
        {
            string entry="";
            if (i < roster.Count()) entry=roster[i];
            if (i==0 && !roster.Count()) entry="Пока никого";
            if (i == 9 && roster.Count() > 10) entry="...";
            BT_Label(key+i.ToString(),entry);
        }
    }
    override void Update(float timeslice)
    {
        super.Update(timeslice);
        PlayerBase p=PlayerBase.Cast(GetGame().GetPlayer());
        if (!p || !p.IsAlive() || p.BT_Team != 0)
        {
            Close();
            return;
        }
        if (!layoutRoot) return;
        if (BT_Pending && GetGame().GetTime() >= BT_RetryAt)
        {
            if (BT_Attempts < 3) BT_SendChoice();
            else
            {
                BT_Pending=0;
                BT_TimedOut=true;
                BT_Label("Status","Нет ответа. Нажми «Вступить» ещё раз или Esc для выхода.");
                Print("[TVT] join timed out");
            }
        }
        if (BT_Seen == p.BT_Revision) return;
        BT_Seen=p.BT_Revision;
        BT_List("Red",p.BT_Red);
        BT_List("Blue",p.BT_Blue);
        if (!BT_Pending && !BT_TimedOut) BT_Label("Status",p.BT_Status);
    }
    void BT_Pause()
    {
        MissionGameplay game=MissionGameplay.Cast(GetGame().GetMission());
        if (game) game.BT_WantsPause=true;
    }
    override bool OnKeyDown(Widget w, int x, int y, int key)
    {
        if (key==KeyCode.KC_ESCAPE)
        {
            BT_Pause();
            return true;
        }
        return super.OnKeyDown(w,x,y,key);
    }
    override bool OnClick(Widget w, int x, int y, int button)
    {
        if (button != MouseState.LEFT) return false;
        if (w.GetName()=="PauseBtn")
        {
            BT_Pause();
            return true;
        }
        int choice=0;
        if (w.GetName()=="RedBtn") choice=1;
        if (w.GetName()=="BlueBtn") choice=2;
        if (!choice) return super.OnClick(w,x,y,button);
        PlayerBase p=PlayerBase.Cast(GetGame().GetPlayer());
        if (!p || p.BT_Team != 0 || BT_Pending) return true;
        BT_TimedOut=false;
        BT_Attempts=0;
        BT_Pending=choice;
        BT_SendChoice();
        return true;
    }
}

modded class MissionGameplay
{
    bool BT_WantsPause;
    protected bool BT_HadChoice;
    protected Widget BT_Panel;
    protected int BT_LastRevision = -1;
    protected PlayerBase BT_LastOwner;
    protected int BT_LastSecond = -1;
    protected int BT_LastRestartSecond = -2;

    void BT_Draw(PlayerBase player)
    {
        if (!BT_Panel) BT_Panel=GetGame().GetWorkspace().CreateWidgets("PDRSTeam/gui/Lobby.layout");
        if (!BT_Panel) return;
        if (BT_LastOwner!=player || BT_LastRevision!=player.BT_Revision)
        {
            BT_LastOwner=player;
            BT_LastRevision=player.BT_Revision;
            TextWidget red=TextWidget.Cast(BT_Panel.FindAnyWidget("RedPoints"));
            TextWidget blue=TextWidget.Cast(BT_Panel.FindAnyWidget("BluePoints"));
            TextWidget phase=TextWidget.Cast(BT_Panel.FindAnyWidget("Phase"));
            red.SetText(player.BT_RedScore.ToString());
            blue.SetText(player.BT_BlueScore.ToString());
            phase.SetText(player.BT_Status);
            BT_Panel.FindAnyWidget("RedYou").Show(player.BT_Team==1);
            BT_Panel.FindAnyWidget("BlueYou").Show(player.BT_Team==2);
            Widget resultPanel=BT_Panel.FindAnyWidget("Result");
            array<string> parts=new array<string>;
            player.BT_Banner.Split("|",parts);
            resultPanel.Show(parts.Count()==3);
            if (parts.Count()==3)
            {
                TextWidget headline=TextWidget.Cast(resultPanel.FindAnyWidget("Headline"));
                TextWidget details=TextWidget.Cast(resultPanel.FindAnyWidget("Details"));
                headline.SetText(parts[1]);
                int tint=ARGB(255,244,211,142);
                if (parts[0]=="1") tint=ARGB(255,255,120,105);
                if (parts[0]=="2") tint=ARGB(255,108,197,255);
                headline.SetColor(tint);
                details.SetText(parts[2]);
            }
        }
        int elapsed=(GetGame().GetTime()-player.BT_SyncTime)/1000;
        int left=player.BT_Seconds - elapsed;
        if (left < 0) left=0;
        if (BT_LastSecond!=left)
        {
            BT_LastSecond=left;
            int minutes=left/60;
            int seconds=left%60;
            TextWidget timer=TextWidget.Cast(BT_Panel.FindAnyWidget("Clock"));
            timer.SetText(minutes.ToStringLen(2) + ":" + seconds.ToStringLen(2));
            if (left <= 10 && left > 0) timer.SetColor(ARGB(255,255,171,77));
            else timer.SetColor(ARGB(255,251,250,242));
        }
        TextWidget summary=TextWidget.Cast(BT_Panel.FindAnyWidget("BTStats"));
        summary.SetText(player.BT_Summary);
        Widget alarm=BT_Panel.FindAnyWidget("ZoneWarning");
        alarm.Show(player.BT_Warning>0);
        if (player.BT_Warning>0)
        {
            TextWidget count=TextWidget.Cast(alarm.FindAnyWidget("ZoneSeconds"));
            count.SetText("ВЕРНИСЬ В ЗОНУ   /   " + player.BT_Warning + " сек.");
            if (player.BT_Warning<=5) count.SetColor(ARGB(255,255,86,67));
            else count.SetColor(ARGB(255,255,207,118));
        }
        BT_Panel.Show(true);
        int restartLeft=player.BT_RestartSeconds;
        if (restartLeft>0)
            restartLeft=Math.Max(0,restartLeft - (GetGame().GetTime() - player.BT_RestartSyncTime)/1000);
        if (BT_LastRestartSecond!=restartLeft)
        {
            BT_LastRestartSecond=restartLeft;
            TextWidget restartClock=TextWidget.Cast(BT_Panel.FindAnyWidget("RestartClock"));
            if (restartLeft>0)
            {
                int restartHours=restartLeft/3600;
                int restartMinutes=(restartLeft/60)%60;
                int restartSeconds=restartLeft%60;
                restartClock.SetText("Рестарт " + restartHours.ToStringLen(2) + ":" + restartMinutes.ToStringLen(2) + ":" + restartSeconds.ToStringLen(2));
            }
            else if (restartLeft==0)
                restartClock.SetText("Рестарт после раунда");
            else
                restartClock.SetText("");
        }
    }
    protected PlayerBase BT_Dead;
    protected int BT_RespawnAt;
    protected float BT_Elapsed;

    override UIScriptedMenu CreateScriptedMenu(int id)
    {
        if (id!=BTChoiceMenu.BT_MENU_ID) return super.CreateScriptedMenu(id);
        BTChoiceMenu menu = new BTChoiceMenu;
        menu.SetID(id);
        return menu;
    }
    override void OnMissionFinish()
    {
        if (BT_Panel) BT_Panel.Unlink();
        BT_Panel=null;
        super.OnMissionFinish();
    }
    override void OnUpdate(float timeslice)
    {
        super.OnUpdate(timeslice);
        UIScriptedMenu current=GetGame().GetUIManager().GetMenu();
        BTChoiceMenu chooser=BTChoiceMenu.Cast(current);
        if (chooser && GetUApi().GetInputByID(UAUIBack).LocalPress()) BT_WantsPause=true;
        // Some input profiles let the engine dismiss the picker before OnKeyDown.
        if (BT_HadChoice && !current)
        {
            PlayerBase owner=PlayerBase.Cast(GetGame().GetPlayer());
            if (owner && owner.IsAlive() && owner.BT_Team==0) BT_WantsPause=true;
        }
        BT_HadChoice=chooser!=null;
        if (BT_WantsPause)
        {
            BT_WantsPause=false;
            BT_HadChoice=false;
            if (chooser || !current) Pause();
            return;
        }
        BT_Elapsed+=timeslice;
        if (BT_Elapsed < 0.2) return;
        BT_Elapsed=0;
        PlayerBase p=PlayerBase.Cast(GetGame().GetPlayer());
        if (BT_Panel && (!p || !p.IsAlive() || p.BT_Team <= 0 || !p.IsPlayerLoaded() || current || IsPlayerRespawning())) BT_Panel.Show(false);
        if (!p || p.BT_Team < 0 || IsPlayerRespawning()) return;
        if (!p.IsAlive())
        {
            if (BT_Dead!=p)
            {
                BT_Dead=p;
                BT_RespawnAt=GetGame().GetTime()+5000;
            }
            if (GetGame().GetTime()>=BT_RespawnAt && GetGame().CanRespawnPlayer() && !GetGame().GetUIManager().GetMenu())
            {
                GetGame().GetMenuDefaultCharacterData(false).SetRandomCharacterForced(true);
                GetGame().RespawnPlayer();
                p.SimulateDeath(true);
                GetGame().GetCallQueue(CALL_CATEGORY_GUI).Call(p.ShowDeadScreen,true,0);
                SetPlayerRespawning(true);
            }
            return;
        }
        BT_Dead=null;
        if (!p.IsPlayerLoaded() || GetGame().GetUIManager().GetMenu()) return;
        if (p.BT_Team==0)
        {
            BT_HadChoice = GetGame().GetUIManager().EnterScriptedMenu(BTChoiceMenu.BT_MENU_ID,null) != null;
            return;
        }
        BT_Draw(p);
    }
}
