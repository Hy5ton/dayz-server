modded class ChatInputMenu
{
    override bool OnChange(Widget w, int x, int y, bool finished)
    {
        if (finished && layoutRoot)
        {
            EditBoxWidget box=EditBoxWidget.Cast(layoutRoot.FindAnyWidget("InputEditBoxWidget"));
            if (box)
            {
                string msg=box.GetText();
                msg.TrimInPlace();
                msg.ToLower();
                if (msg=="!bt" || msg.IndexOf("!bt ")==0)
                {
                    ScriptRPC cmd=new ScriptRPC();
                    cmd.Write(msg);
                    cmd.Send(null,PlayerBase.BT_COMMAND,true);
                    box.SetText("");
                }
            }
        }
        return super.OnChange(w,x,y,finished);
    }
}

modded class MapMenu
{
    protected CanvasWidget BT_Bounds;
    protected TextWidget BT_MapWarning;
    override void OnShow()
    {
        super.OnShow();
        PlayerBase selfPlayer=PlayerBase.Cast(GetGame().GetPlayer());
        if (selfPlayer && m_MapWidgetInstance)
        {
            m_MapWidgetInstance.SetScale(0.055);
            m_MapWidgetInstance.SetMapPos(selfPlayer.GetPosition());
        }
    }
    override void Update(float timeslice)
    {
        super.Update(timeslice);
        PlayerBase p=PlayerBase.Cast(GetGame().GetPlayer());
        if (!p || !m_MapWidgetInstance || !p.BT_Region || p.BT_Region.Count()<3) return;
        if (!BT_MapWarning) BT_MapWarning=TextWidget.Cast(GetGame().GetWorkspace().CreateWidgets("PDRSTeam/gui/MapWarning.layout",layoutRoot));
        if (BT_MapWarning)
        {
            BT_MapWarning.Show(p.BT_Warning>0);
            if (p.BT_Warning>0) BT_MapWarning.SetText("ВЕРНИСЬ В ЗОНУ   /   " + p.BT_Warning + " сек.");
        }
        if (!BT_Bounds) BT_Bounds=CanvasWidget.Cast(GetGame().GetWorkspace().CreateWidgets("PDRSTeam/gui/Zone.layout",m_MapWidgetInstance));
        if (!BT_Bounds) return;
        BT_Bounds.Clear();
        int n=p.BT_Region.Count();
        vector prev=m_MapWidgetInstance.MapToScreen(p.BT_Region[n - 1]);
        foreach (vector pt: p.BT_Region)
        {
            vector curr=m_MapWidgetInstance.MapToScreen(pt);
            BT_Bounds.DrawLine(prev[0],prev[1],curr[0],curr[1],4,ARGB(165,36,22,18));
            BT_Bounds.DrawLine(prev[0],prev[1],curr[0],curr[1],2,ARGB(255,255,124,39));
            prev=curr;
        }
        if (p.BT_HasFlag)
        {
            vector flag=m_MapWidgetInstance.MapToScreen(p.BT_FlagPosition);
            int color=ARGB(255,255,225,95);
            float x=flag[0];
            float y=flag[1];
            BT_Bounds.DrawLine(x,y+5,x,y - 14,3,color);
            BT_Bounds.DrawLine(x,y - 14,x+12,y - 10,3,color);
            BT_Bounds.DrawLine(x+12,y - 10,x,y - 6,3,color);
        }
    }
}
