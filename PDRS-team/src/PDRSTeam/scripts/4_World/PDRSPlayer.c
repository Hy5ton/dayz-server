modded class PlayerBase
{
    static const int BT_JOIN = 7624111;
    static const int BT_STATE = 7624102;
    static const int BT_COMMAND = 7624150;
    static const int BT_INFO = 7624151;
    static const int BT_MAP = 7624152;
    static const int BT_REPLY = 7624153;
    static const int BT_RESTART = 7624154;
    static ref ScriptInvoker BT_Death = new ScriptInvoker();
    int BT_OutsideEnd;
    int BT_NextMap;
    int BT_NextCommand;
    int BT_Warning;
    int BT_SpawnTimeMs;
    int BT_RestartSeconds = -1;
    int BT_RestartSyncTime;
    bool BT_HasFlag;
    vector BT_FlagPosition;
    string BT_Summary;
    string BT_UID;
    ref array<vector> BT_Region = new array<vector>;
    override void EEKilled(Object killer)
    {
        if (GetGame().IsServer()) BT_Death.Invoke(this,killer);
        super.EEKilled(killer);
    }
    int BT_Team = -1;
    string BT_Red;
    string BT_Blue;
    string BT_Status;
    int BT_RedScore;
    int BT_BlueScore;
    int BT_Seconds;
    int BT_SyncTime;
    string BT_Banner;
    int BT_Revision;
    bool BT_Offline;
    bool BT_AtLobby;
    int BT_Slot;

    override void OnRPC(PlayerIdentity sender, int rpc_type, ParamsReadContext ctx)
    {
        if (rpc_type==BT_RESTART)
        {
            if (GetGame().IsServer()) return;
            Param1<int> restart;
            if (ctx.Read(restart) && restart)
            {
                BT_RestartSeconds=restart.param1;
                BT_RestartSyncTime=GetGame().GetTime();
            }
            return;
        }
        if (rpc_type==BT_INFO)
        {
            if (GetGame().IsServer()) return;
            Param2<int,string> detail;
            if (ctx.Read(detail) && detail)
            {
                BT_Warning=detail.param1;
                BT_Summary=detail.param2;
            }
            return;
        }
        if (rpc_type==BT_MAP)
        {
            if (GetGame().IsServer()) return;
            array<vector> region = new array<vector>;
            if (ctx.Read(region))
            {
                BT_Region=region;
                vector flagPosition;
                if (ctx.Read(flagPosition))
                {
                    BT_FlagPosition=flagPosition;
                    BT_HasFlag=true;
                }
            }
            return;
        }
        if (rpc_type==BT_REPLY)
        {
            if (GetGame().IsServer()) return;
            Param1<string> reply;
            if (!ctx.Read(reply)) return;
            if (reply) GetGame().GetMission().OnEvent(ChatMessageEventTypeID,new ChatMessageEventParams(CCSystem,"",reply.param1,""));
            return;
        }
        if (rpc_type == BT_STATE)
        {
            if (GetGame().IsServer()) return;
            Param8<int,string,string,string,int,int,int,string> info;
            if (!ctx.Read(info) || !info) return;
            if (BT_Team != info.param1) Print("[TVT] confirmed team " + info.param1);
            BT_Team = info.param1;
            BT_Red = info.param2;
            BT_Blue = info.param3;
            BT_Status = info.param4;
            BT_RedScore=info.param5;
            BT_BlueScore=info.param6;
            BT_Seconds=info.param7;
            BT_SyncTime=GetGame().GetTime();
            BT_Banner=info.param8;
            BT_Revision++;
            return;
        }
        super.OnRPC(sender,rpc_type,ctx);
    }
}
