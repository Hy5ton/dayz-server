class CfgPatches
{
 class PDRSTeam
 {
  units[]={}; weapons[]={}; requiredVersion=0.1;
  requiredAddons[]={"DZ_Data","DZ_Scripts"};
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
