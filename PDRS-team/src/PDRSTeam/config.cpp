class CfgPatches
{
 class PDRSTeam
 {
  units[]={"PDRS_RoundFlag"}; weapons[]={}; requiredVersion=0.1;
  requiredAddons[]={"DZ_Data","DZ_Scripts","DZ_Gear_Camping"};
 };
};
class CfgVehicles
{
 class StaticFlagPole;
 class PDRS_RoundFlag: StaticFlagPole
 {
  scope=2;
  displayName="Флаг раунда";
 };
};
class CfgMods
{
 class PDRSTeam
 {
  dir="PDRSTeam"; name="PDRS-team"; type="mod";
  dependencies[]={"World","Mission"};
  class defs
  {
   class worldScriptModule { value=""; files[]={"PDRSTeam/scripts/4_World"}; };
   class missionScriptModule { value=""; files[]={"PDRSTeam/scripts/5_Mission"}; };
  };
 };
};
