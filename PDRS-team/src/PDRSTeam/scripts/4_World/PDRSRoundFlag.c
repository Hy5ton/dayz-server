class PDRS_RoundFlag: StaticFlagPole
{
    static ref ScriptInvoker BT_Captured = new ScriptInvoker();
    bool BT_CaptureOpen;

    void PDRS_RoundFlag()
    {
        RegisterNetSyncVariableBool("BT_CaptureOpen");
    }

    bool BT_Build()
    {
        FullyBuild();
        if (!GetInventory().CreateAttachment("Flag_DayZ")) return false;
        AnimateFlagEx(1);
        SetAllowDamage(false);
        BT_SetCaptureOpen(false);
        return true;
    }

    void BT_SetCaptureOpen(bool open)
    {
        BT_CaptureOpen=open;
        if (open) AnimateFlagEx(1);
        GetInventory().SetSlotLock(InventorySlots.GetSlotIdFromString("Material_FPole_Flag"),true);
        SetSynchDirty();
    }
}

modded class ActionManipulateFlagCB
{
    override void CreateActionComponent()
    {
        if (PDRS_RoundFlag.Cast(m_ActionData.m_Target.GetObject()))
            m_ActionData.m_ActionComponent=new CAContinuousTime(30.0);
        else
            super.CreateActionComponent();
    }
}

modded class ActionRaiseFlag
{
    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        PDRS_RoundFlag flag=PDRS_RoundFlag.Cast(target.GetObject());
        if (flag && (!flag.BT_CaptureOpen || player.IsUnconscious())) return false;
        return super.ActionCondition(player,target,item);
    }

    override void OnFinishProgressServer(ActionData action_data)
    {
        PDRS_RoundFlag flag=PDRS_RoundFlag.Cast(action_data.m_Target.GetObject());
        if (!flag)
        {
            super.OnFinishProgressServer(action_data);
            return;
        }
        if (flag.BT_CaptureOpen) PDRS_RoundFlag.BT_Captured.Invoke(flag,action_data.m_Player);
    }
}

modded class ActionLowerFlag
{
    override bool ActionCondition(PlayerBase player, ActionTarget target, ItemBase item)
    {
        if (PDRS_RoundFlag.Cast(target.GetObject())) return false;
        return super.ActionCondition(player,target,item);
    }
}
