// Generated from pd2rX 254749de (files/data/hd/items/{items,uniques,sets}.json and the tier columns of
// files/data/global/excel/{weapons,armor}.txt) by a one-off script (BRODIABLO/Diablo#858). Regenerate from the same
// files when PD2R's item art lists change; never edit by hand.
#pragma once

#include <cstdint>

namespace item_art {

struct NamedArt {
	const char* key;  // the item's name, snake-cased: lowercase, apostrophes dropped, other runs of non-alphanumerics '_'
	const char* art[3];  // normal, uber, ultra
};
struct CodeArt {
	uint32_t code;  // the item code's four characters, first in the low byte
	uint8_t tier;   // 0 normal, 1 exceptional (uber), 2 elite (ultra); 0 for a base with no tier column
	const char* folder;  // weapon, armor or misc: the asset's folder under data/hd/global/ui/items
	const char* asset;
};

inline constexpr NamedArt UniqueArt[] = {
	{"abyssal_ward", {"pd2/invcqv_ward", "pd2/invcqv_ward", "pd2/invcqv_ward"}},
	{"achilles_strike", {"axe/balanced_axe", "axe/balanced_axe", "axe/balanced_axe"}},
	{"aetherwing", {"pd2/invqvr_lightning", "pd2/invqvr_lightning", "pd2/invqvr_lightning"}},
	{"aidans_scar", {"h2h/scissors_katar", "h2h/scissors_katar", "h2h/scissors_katar"}},
	{"akarats_devotion", {"scepter/grand_scepter", "scepter/grand_scepter", "scepter/grand_scepter"}},
	{"alma_negra", {"shield/rondache", "shield/rondache", "shield/rondache"}},
	{"amulet_of_the_viper", {"amulet/viper_amulet", "amulet/viper_amulet", "amulet/viper_amulet"}},
	{"andariels_visage", {"helmet/mask", "helmet/mask", "helmet/mask"}},
	{"annihilus", {"quest/mephisto_soul_stone", "quest/mephisto_soul_stone", "quest/mephisto_soul_stone"}},
	{"anvilguard_strap", {"quiver/bolts", "quiver/bolts", "quiver/bolts"}},
	{"arachnid_mesh", {"belt/sash_l", "belt/sash_l", "belt/sash_l"}},
	{"ariocs_needle", {"spear/spear", "spear/spear", "spear/spear"}},
	{"arkaines_valor", {"armor/splint_mail", "armor/splint_mail", "armor/splint_mail"}},
	{"arm_of_king_leoric", {"wand/gravenspine", "wand/gravenspine", "wand/gravenspine"}},
	{"arreats_face", {"helmet/avenger_guard", "helmet/avenger_guard", "helmet/avenger_guard"}},
	{"ars_aldiablolos", {"grimoires/ars_aldiablolos", "grimoires/ars_aldiablolos", "grimoires/ars_aldiablolos"}},
	{"ars_dulmephistos", {"grimoires/ars_aldiablolos", "grimoires/ars_aldiablolos", "grimoires/ars_aldiablolos"}},
	{"ars_torbaalos", {"grimoires/ars_aldiablolos", "grimoires/ars_aldiablolos", "grimoires/ars_aldiablolos"}},
	{"athenas_wrath", {"polearm/athenas_wrath", "polearm/athenas_wrath", "polearm/athenas_wrath"}},
	{"atmas_scarab", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"atmas_wail", {"armor/gothic_plate", "armor/gothic_plate", "armor/gothic_plate"}},
	{"azurewrath", {"sword/crystal_sword", "sword/crystal_sword", "sword/crystal_sword"}},
	{"baezils_vortex", {"mace/flail", "mace/flail", "mace/flail"}},
	{"balefire", {"quiver/arrows", "quiver/arrows", "quiver/arrows"}},
	{"band_of_skulls", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
	{"bane_ash", {"staff/short_staff", "staff/short_staff", "staff/short_staff"}},
	{"bannerlords_call", {"pd2/invcqv_banner", "pd2/invcqv_banner", "pd2/invcqv_banner"}},
	{"baranars_star", {"mace/bloodrise", "mace/bloodrise", "mace/bloodrise"}},
	{"basilisks_quill", {"pd2/invqvr_poison", "pd2/invqvr_poison", "pd2/invqvr_poison"}},
	{"bing_sz_wang", {"sword/claymore", "sword/claymore", "sword/claymore"}},
	{"black_cleft", {"charm/charm_large", "charm/charm_large", "charm/charm_large"}},
	{"black_hades", {"armor/full_plate_mail", "armor/full_plate_mail", "armor/full_plate_mail"}},
	{"blackbogs_sharp", {"knife/the_jade_tan_do", "knife/the_jade_tan_do", "knife/the_jade_tan_do"}},
	{"blackhand_key", {"wand/blackhand_key", "wand/blackhand_key", "wand/blackhand_key"}},
	{"blackhorns_face", {"helmet/mask", "helmet/mask", "helmet/mask"}},
	{"blackleach_blade", {"polearm/voulge", "polearm/voulge", "polearm/voulge"}},
	{"blackoak_shield", {"shield/umbral_disk", "shield/umbral_disk", "shield/umbral_disk"}},
	{"blacktongue", {"sword/blacktongue", "sword/blacktongue", "sword/blacktongue"}},
	{"blade_of_ali_baba", {"sword/falchion", "sword/falchion", "sword/falchion"}},
	{"bladebone", {"axe/double_axe", "axe/double_axe", "axe/double_axe"}},
	{"bladebuckle", {"belt/girdle_h", "belt/girdle_h", "belt/girdle_h"}},
	{"blastbark", {"bow/long_war_bow", "bow/long_war_bow", "bow/long_war_bow"}},
	{"blinkbats_form", {"armor/leather_armor", "armor/leather_armor", "armor/leather_armor"}},
	{"blood_crescent", {"sword/blood_crescent", "sword/blood_crescent", "sword/blood_crescent"}},
	{"bloodfist", {"glove/heavy_gloves", "glove/heavy_gloves", "glove/heavy_gloves"}},
	{"bloodletter", {"sword/short_sword", "sword/short_sword", "sword/short_sword"}},
	{"bloodmoon", {"sword/hexfire", "sword/hexfire", "sword/hexfire"}},
	{"bloodpact_shard", {"knife/dirk", "knife/dirk", "knife/dirk"}},
	{"bloodravens_charge", {"bow/stag_bow", "bow/stag_bow", "bow/stag_bow"}},
	{"bloodrise", {"mace/bloodrise", "mace/bloodrise", "mace/bloodrise"}},
	{"bloodthief", {"spear/brandistock", "spear/soulfeast_tine", "spear/brandistock"}},
	{"bloodtree_stump", {"hammer/maul", "hammer/maul", "hammer/maul"}},
	{"bone_break", {"charm/charm_large", "charm/charm_large", "charm/charm_large"}},
	{"boneflame", {"voodoo_head/gargoyle_head", "voodoo_head/gargoyle_head", "voodoo_head/gargoyle_head"}},
	{"boneflesh", {"armor/plate_mail", "armor/plate_mail", "armor/plate_mail"}},
	{"bonehew", {"polearm/bardiche", "polearm/bardiche", "polearm/bardiche"}},
	{"boneshade", {"wand/gravenspine", "wand/gravenspine", "wand/gravenspine"}},
	{"boneslayer_blade", {"axe/brainhew", "axe/brainhew", "axe/brainhew"}},
	{"bonesob", {"hammer/bonesob", "hammer/bonesob", "hammer/bonesob"}},
	{"brainhew", {"axe/brainhew", "axe/brainhew", "axe/brainhew"}},
	{"brimstone_rain", {"staff/battle_staff", "staff/battle_staff", "staff/battle_staff"}},
	{"bul_kathos_wedding_band", {"ring/ring", "ring/ring", "ring/ring"}},
	{"buriza_do_kyanon", {"bow/hellcast", "bow/hellcast", "bow/hellcast"}},
	{"butchers_pupil", {"axe/deathspade", "axe/deathspade", "axe/deathspade"}},
	{"bverrit_keep", {"shield/bverrit_keep", "shield/bverrit_keep", "shield/bverrit_keep"}},
	{"cage_of_the_unsullied", {"armor/chain_mail", "armor/chain_mail", "armor/chain_mail"}},
	{"carin_shard", {"wand/yew_wand", "wand/yew_wand", "wand/yew_wand"}},
	{"carrion_wind", {"ring/ring", "ring/ring", "ring/ring"}},
	{"cerebus", {"pelt/wolf_head", "pelt/wolf_head", "pelt/wolf_head"}},
	{"chance_guards", {"glove/bracers_m", "glove/bracers_m", "glove/bracers_m"}},
	{"chromatic_ire", {"staff/lazarus_spire", "staff/lazarus_spire", "staff/lazarus_spire"}},
	{"cliffkiller", {"bow/long_battle_bow", "bow/long_battle_bow", "bow/long_battle_bow"}},
	{"cloudcrack", {"sword/blacktongue", "sword/blacktongue", "sword/blacktongue"}},
	{"coif_of_glory", {"helmet/coif_of_glory", "helmet/coif_of_glory", "helmet/coif_of_glory"}},
	{"cold_rupture", {"charm/charm_large", "charm/charm_large", "charm/charm_large"}},
	{"coldkill", {"axe/the_gnasher", "axe/the_gnasher", "axe/the_gnasher"}},
	{"coldsteel_eye", {"sword/blood_crescent", "sword/blood_crescent", "sword/blood_crescent"}},
	{"constricting_ring", {"ring/ring", "ring/ring", "ring/ring"}},
	{"corpsemourn", {"armor/corpsemourn", "armor/corpsemourn", "armor/corpsemourn"}},
	{"crack_of_the_heavens", {"charm/charm_large", "charm/charm_large", "charm/charm_large"}},
	{"crackleshot", {"bow/hunters_bow", "bow/hunters_bow", "bow/hunters_bow"}},
	{"crainte_vomir", {"sword/shadowfang", "sword/shadowfang", "sword/shadowfang"}},
	{"cranebeak", {"axe/mindrend", "axe/mindrend", "axe/mindrend"}},
	{"crescent_moon", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"crow_caw", {"armor/scale_mail", "armor/scale_mail", "armor/scale_mail"}},
	{"crown_of_ages", {"helmet/crown", "helmet/crown_of_thieves", "helmet/crown"}},
	{"crown_of_thieves", {"helmet/crown_of_thieves", "helmet/crown_of_thieves", "helmet/crown_of_thieves"}},
	{"crushflange", {"mace/mace", "mace/mace", "mace/mace"}},
	{"culwens_point", {"sword/war_sword", "sword/war_sword", "sword/war_sword"}},
	{"cutthroat1", {"h2h/claws", "h2h/claws", "h2h/claws"}},
	{"cutthroat_1", {"h2h/claws", "h2h/claws", "h2h/claws"}},
	{"cyclopean_roar", {"helmet/jawbone_cap", "helmet/jawbone_cap", "helmet/jawbone_cap"}},
	{"dark_abyss", {"armor/gothic_plate", "armor/gothic_plate", "armor/gothic_plate"}},
	{"dark_clan_crusher", {"club/felloak", "club/felloak", "club/felloak"}},
	{"darkfear", {"helmet/helm", "helmet/helm", "helmet/helm"}},
	{"darkforge_spawn", {"voodoo_head/demon_head", "voodoo_head/demon_head", "voodoo_head/demon_head"}},
	{"darkglow", {"armor/ring_mail", "armor/ring_mail", "armor/ring_mail"}},
	{"darksight_helm", {"helmet/duskdeep", "helmet/duskdeep", "helmet/duskdeep"}},
	{"dclone_trophy", {"charm/charm_small", "charm/charm_small", "charm/charm_small"}},
	{"deathbit", {"knife/throwing_knife", "knife/throwing_knife", "knife/throwing_knife"}},
	{"deathcleaver", {"axe/war_axe", "axe/war_axe", "axe/war_axe"}},
	{"deathspade", {"axe/deathspade", "axe/deathspade", "axe/deathspade"}},
	{"deathss_web", {"wand/grim_wand", "wand/blackhand_key", "wand/grim_wand"}},
	{"defenders_bile", {"../misc/body_part/fragment_poison", "../misc/body_part/fragment_poison", "../misc/body_part/fragment_poison"}},
	{"defenders_fire", {"../misc/body_part/fragment_fire", "../misc/body_part/fragment_fire", "../misc/body_part/fragment_fire"}},
	{"demon_machine", {"bow/doomspittle", "bow/doomspittle", "bow/doomspittle"}},
	{"demonhorns_edge", {"helmet/horned_helm", "helmet/horned_helm", "helmet/horned_helm"}},
	{"demonlimb", {"club/stoutnail", "club/stoutnail", "club/stoutnail"}},
	{"demons_arch", {"javelin/short_spear", "javelin/short_spear", "javelin/short_spear"}},
	{"denmother", {"pelt/hawk_helm", "pelt/hawk_helm", "pelt/hawk_helm"}},
	{"dev_charm", {"charm/charm_small", "charm/charm_small", "charm/charm_small"}},
	{"dimoaks_hew", {"polearm/bardiche", "polearm/bardiche", "polearm/bardiche"}},
	{"djinnslayer", {"sword/blood_crescent", "sword/blood_crescent", "sword/blood_crescent"}},
	{"doombringer", {"sword/blacktongue", "sword/blacktongue", "sword/blacktongue"}},
	{"dooms_finger", {"pd2/invqvr_deadly", "pd2/invqvr_deadly", "pd2/invqvr_deadly"}},
	{"doomspittle", {"bow/doomspittle", "bow/doomspittle", "bow/doomspittle"}},
	{"draculs_grasp", {"glove/heavy_gloves", "glove/heavy_gloves", "glove/heavy_gloves"}},
	{"dragonscale", {"shield/aerin_shield", "shield/aerin_shield", "shield/aerin_shield"}},
	{"dreadfang", {"sword/two_handed_sword", "sword/two_handed_sword", "sword/two_handed_sword"}},
	{"duriels_shell", {"armor/breast_plate", "armor/breast_plate", "armor/breast_plate"}},
	{"duskdeep", {"helmet/duskdeep", "helmet/duskdeep", "helmet/duskdeep"}},
	{"dwarf_star", {"ring/ring", "ring/ring", "ring/ring"}},
	{"eaglehorn", {"bow/long_battle_bow", "bow/long_battle_bow", "bow/long_battle_bow"}},
	{"earthshaker", {"hammer/war_hammer", "hammer/war_hammer", "hammer/war_hammer"}},
	{"earthshifter", {"hammer/great_maul", "hammer/the_gavel_of_pain", "hammer/great_maul"}},
	{"ebonbane", {"bow/reflex_bow", "bow/reflex_bow", "bow/reflex_bow"}},
	{"embersworn", {"orb/smoked_sphere", "orb/smoked_sphere", "orb/smoked_sphere"}},
	{"endlesshail", {"bow/piercerib", "bow/piercerib", "bow/piercerib"}},
	{"entropy_locket", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"ephemeral", {"shield/targe", "shield/targe", "shield/targe"}},
	{"eschutas_temper", {"orb/sacred_globe", "orb/sacred_globe", "orb/sacred_globe"}},
	{"ethereal_edge", {"axe/broad_axe", "axe/broad_axe", "axe/broad_axe"}},
	{"executioners_justice", {"axe/giant_axe", "axe/the_minataur", "axe/giant_axe"}},
	{"fathom", {"orb/dragon_stone", "orb/dragon_stone", "orb/dragon_stone"}},
	{"fechmars_axe", {"axe/large_axe", "axe/large_axe", "axe/large_axe"}},
	{"felloak", {"club/felloak", "club/felloak", "club/felloak"}},
	{"fenris", {"pelt/wolf_head", "pelt/wolf_head", "pelt/wolf_head"}},
	{"firelizards_talons", {"h2h/claws", "h2h/claws", "h2h/claws"}},
	{"flame_rift", {"charm/charm_large", "charm/charm_large", "charm/charm_large"}},
	{"flamebellow", {"sword/kinemils_awl", "sword/kinemils_awl", "sword/kinemils_awl"}},
	{"fleshrender", {"club/stoutnail", "club/stoutnail", "club/stoutnail"}},
	{"fleshripper", {"knife/the_jade_tan_do", "knife/the_jade_tan_do", "knife/the_jade_tan_do"}},
	{"frostburn", {"glove/gaunlets_h", "glove/gaunlets_h", "glove/gaunlets_h"}},
	{"frostwind", {"sword/hellplague", "sword/hellplague", "sword/hellplague"}},
	{"frozen_sorrow", {"pd2/invcqv_cold", "pd2/invcqv_cold", "pd2/invcqv_cold"}},
	{"gargoyles_bite", {"javelin/throwing_spear", "javelin/throwing_spear", "javelin/throwing_spear"}},
	{"gheeds_fortune", {"charm/charm_large", "charm/charm_large", "charm/charm_large"}},
	{"gheeds_wager", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
	{"ghostflame", {"knife/blade", "knife/stormspike", "knife/blade"}},
	{"ghoulhide", {"glove/bracers_m", "glove/bracers_m", "glove/bracers_m"}},
	{"giant_maimer", {"polearm/voulge", "polearm/voulge", "polearm/voulge"}},
	{"giantskull", {"helmet/bone_helm", "helmet/bone_helm", "helmet/bone_helm"}},
	{"gimmershred", {"axe/throwing_axe", "axe/throwing_axe", "axe/throwing_axe"}},
	{"ginthers_rift", {"sword/ginthers_rift", "sword/ginthers_rift", "sword/ginthers_rift"}},
	{"gleamscythe", {"sword/gleamscythe", "sword/gleamscythe", "sword/gleamscythe"}},
	{"gloomstrap", {"belt/belt_m", "belt/belt_m", "belt/belt_m"}},
	{"goblin_toe", {"boot/light_plate_boots", "boot/light_plate_boots", "boot/light_plate_boots"}},
	{"godstrike_arch", {"bow/long_war_bow", "bow/long_war_bow", "bow/long_war_bow"}},
	{"goldskin", {"armor/goldskin", "armor/goldskin", "armor/goldskin"}},
	{"goldwrap", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
	{"gorefoot", {"boot/heavy_boots", "boot/heavy_boots", "boot/heavy_boots"}},
	{"gorerider", {"boot/plate_boots", "boot/plate_boots", "boot/plate_boots"}},
	{"goreshovel", {"axe/broad_axe", "axe/broad_axe", "axe/broad_axe"}},
	{"gravenspine", {"wand/gravenspine", "wand/gravenspine", "wand/gravenspine"}},
	{"gravepalm", {"glove/heavy_gloves", "glove/heavy_gloves", "glove/heavy_gloves"}},
	{"greyform", {"armor/quilted_armor", "armor/quilted_armor", "armor/quilted_armor"}},
	{"griffons_eye", {"circlet/diadem", "circlet/tiara", "circlet/diadem"}},
	{"grims_burning_dead", {"polearm/war_scythe", "polearm/war_scythe", "polearm/war_scythe"}},
	{"griswolds_edge", {"sword/griswolds_edge", "sword/griswolds_edge", "sword/griswolds_edge"}},
	{"guardian_angel", {"armor/plate_mail", "armor/plate_mail", "armor/plate_mail"}},
	{"guardian_naga", {"axe/war_axe", "axe/war_axe", "axe/war_axe"}},
	{"guardians_light", {"../misc/body_part/fragment_magic", "../misc/body_part/fragment_magic", "../misc/body_part/fragment_magic"}},
	{"guardians_thunder", {"../misc/body_part/fragment_lightning", "../misc/body_part/fragment_lightning", "../misc/body_part/fragment_lightning"}},
	{"gull", {"knife/dagger", "knife/dagger", "knife/dagger"}},
	{"gutsiphon", {"bow/doomspittle", "bow/doomspittle", "bow/doomspittle"}},
	{"hadriels_hand", {"sword/broad_sword", "sword/broad_sword", "sword/broad_sword"}},
	{"halaberds_reign", {"helmet/assault_helmet", "helmet/assault_helmet", "helmet/assault_helmet"}},
	{"hand_of_blessed_light", {"scepter/war_scepter", "scepter/war_scepter", "scepter/war_scepter"}},
	{"harlequin_crest", {"helmet/cap_hat", "helmet/cap_hat", "helmet/cap_hat"}},
	{"hawkmail", {"armor/scale_mail", "armor/scale_mail", "armor/scale_mail"}},
	{"headhunters_glory", {"shield/wall_of_the_eyeless", "shield/wall_of_the_eyeless", "shield/wall_of_the_eyeless"}},
	{"headstriker", {"sword/broad_sword", "sword/broad_sword", "sword/broad_sword"}},
	{"heart_carver", {"knife/dirk", "knife/dirk", "knife/dirk"}},
	{"heavenly_garb", {"armor/light_plate", "armor/light_plate", "armor/light_plate"}},
	{"heavens_light", {"scepter/scepter", "scepter/scepter", "scepter/scepter"}},
	{"hell_forge_hammer", {"hammer/hellforge_hammer", "hammer/hellforge_hammer", "hammer/hellforge_hammer"}},
	{"hellcast", {"bow/hellcast", "bow/hellcast", "bow/hellcast"}},
	{"hellclap", {"bow/hellclap", "bow/hellclap", "bow/hellclap"}},
	{"hellfire_torch", {"torch/torch", "torch/torch", "torch/torch"}},
	{"hellmouth", {"glove/gaunlets_h", "glove/gaunlets_h", "glove/gaunlets_h"}},
	{"hellplague", {"sword/hellplague", "sword/hellplague", "sword/hellplague"}},
	{"hellrack", {"bow/hellcast", "bow/hellcast", "bow/hellcast"}},
	{"hellslayer", {"axe/the_chieftan", "axe/the_chieftan", "axe/the_chieftan"}},
	{"herald_of_zakarum", {"shield/aerin_shield", "shield/aerin_shield", "shield/aerin_shield"}},
	{"hexfire", {"sword/hexfire", "sword/hexfire", "sword/hexfire"}},
	{"highlords_wrath", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"homunculus", {"voodoo_head/demon_head", "voodoo_head/demon_head", "voodoo_head/demon_head"}},
	{"hone_sundan", {"spear/spetum", "spear/spetum", "spear/spetum"}},
	{"horadric_staff", {"staff/horadric_staff", "staff/horadric_staff", "staff/horadric_staff"}},
	{"horazons_secrets", {"grimoires/ars_torbaalos", "grimoires/ars_torbaalos", "grimoires/ars_torbaalos"}},
	{"horizons_tornado", {"mace/flail", "mace/flail", "mace/flail"}},
	{"hotspur", {"boot/leather_boots", "boot/leather_boots", "boot/leather_boots"}},
	{"howltusk", {"helmet/great_helm", "helmet/great_helm", "helmet/great_helm"}},
	{"husoldal_evo", {"polearm/halberd", "polearm/halberd", "polearm/halberd"}},
	{"iceblink", {"armor/splint_mail", "armor/splint_mail", "armor/splint_mail"}},
	{"ichorsting", {"bow/ichorsting", "bow/ichorsting", "bow/ichorsting"}},
	{"imperial_palace_map", {"pd2/cartoicon_red_56", "pd2/cartoicon_red_56", "pd2/cartoicon_red_56"}},
	{"infernostride", {"boot/leather_boots", "boot/leather_boots", "boot/leather_boots"}},
	{"irices_shard", {"knife/blade", "knife/stormspike", "knife/blade"}},
	{"ironpelt", {"armor/ironpelt", "armor/ironpelt", "armor/ironpelt"}},
	{"ironstone", {"hammer/war_hammer", "hammer/war_hammer", "hammer/war_hammer"}},
	{"ironward", {"scepter/war_scepter", "scepter/war_scepter", "scepter/war_scepter"}},
	{"iros_torch", {"wand/iros_torch", "wand/iros_torch", "wand/iros_torch"}},
	{"islestrike", {"axe/double_axe", "axe/double_axe", "axe/double_axe"}},
	{"itheraels_path", {"boot/light_plate_boots", "boot/light_plate_boots", "boot/light_plate_boots"}},
	{"jadetalon", {"h2h/katar", "h2h/katar", "h2h/katar"}},
	{"jalals_mane", {"pelt/spirit_mask", "pelt/spirit_mask", "pelt/spirit_mask"}},
	{"kalans_legacy", {"voodoo_head/preserved_head", "voodoo_head/preserved_head", "voodoo_head/preserved_head"}},
	{"kelpie_snare", {"spear/razortine", "spear/razortine", "spear/razortine"}},
	{"kerkes_sanctuary", {"shield/bverrit_keep", "shield/bverrit_keep", "shield/bverrit_keep"}},
	{"khalim_flail", {"mace/khalim_flail", "mace/khalim_flail", "mace/khalim_flail"}},
	{"khalimflail", {"mace/khalim_flail", "mace/khalim_flail", "mace/khalim_flail"}},
	{"kinemils_awl", {"sword/kinemils_awl", "sword/kinemils_awl", "sword/kinemils_awl"}},
	{"kiras_guardian", {"circlet/tiara", "circlet/tiara", "circlet/diadem"}},
	{"knell_striker", {"scepter/scepter", "scepter/scepter", "scepter/scepter"}},
	{"krintizs_skewer", {"sword/krintizs_skewer", "sword/krintizs_skewer", "sword/krintizs_skewer"}},
	{"kuko_shakaku", {"bow/kuko_shakaku", "bow/kuko_shakaku", "bow/kuko_shakaku"}},
	{"lacerator", {"axe/balanced_axe", "axe/balanced_axe", "axe/balanced_axe"}},
	{"lance_guard", {"shield/lance_guard", "shield/lance_guard", "shield/lance_guard"}},
	{"lance_of_yaggai", {"spear/spetum", "spear/spetum", "spear/spetum"}},
	{"langer_briser", {"bow/langer_briser", "bow/langer_briser", "bow/langer_briser"}},
	{"lavagout", {"glove/light_gauntlets", "glove/light_gauntlets", "glove/light_gauntlets"}},
	{"lazarus_spire", {"staff/lazarus_spire", "staff/lazarus_spire", "staff/lazarus_spire"}},
	{"leadcrow", {"bow/leadcrow", "bow/leadcrow", "bow/leadcrow"}},
	{"lenyms_cord", {"belt/sash_l", "belt/sash_l", "belt/sash_l"}},
	{"leorics_mithril_blade", {"sword/claymore", "sword/claymore", "sword/claymore"}},
	{"leviathan", {"armor/field_plate", "armor/field_plate", "armor/field_plate"}},
	{"lidless_wall", {"shield/lidless_wall", "shield/lidless_wall", "shield/lidless_wall"}},
	{"lightsabre", {"sword/lightsabre", "sword/lightsabre", "sword/lightsabre"}},
	{"lycanders_aim", {"bow/reflex_bow", "bow/reflex_bow", "bow/reflex_bow"}},
	{"lycanders_flank", {"spear/maiden_pike", "spear/maiden_pike", "spear/maiden_pike"}},
	{"maelstromwrath", {"wand/yew_wand", "wand/yew_wand", "wand/yew_wand"}},
	{"mage_slayer", {"h2h/katar", "h2h/katar", "h2h/katar"}},
	{"magefist", {"glove/light_gauntlets", "glove/light_gauntlets", "glove/light_gauntlets"}},
	{"magewrath", {"bow/hellclap", "bow/hellclap", "bow/hellclap"}},
	{"manald_heal", {"ring/ring", "ring/ring", "ring/ring"}},
	{"mang_songs_lesson", {"staff/skullcollector", "staff/skullcollector", "staff/skullcollector"}},
	{"maras_kaleidoscope", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"marrowwalk", {"boot/chain_boots", "boot/chain_boots", "boot/chain_boots"}},
	{"martyr", {"voodoo_head/unraveller_head", "voodoo_head/unraveller_head", "voodoo_head/unraveller_head"}},
	{"maxlevel_trophy", {"charm/charm_small", "charm/charm_small", "charm/charm_small"}},
	{"measured_wrath", {"grimoires/measured_wrath", "grimoires/measured_wrath", "grimoires/measured_wrath"}},
	{"medusas_gaze", {"shield/bverrit_keep", "shield/bverrit_keep", "shield/bverrit_keep"}},
	{"mermans_speed", {"boot/leather_boots", "boot/leather_boots", "boot/leather_boots"}},
	{"messerschmidts_reaver", {"axe/brainhew", "axe/brainhew", "axe/brainhew"}},
	{"metalgrid", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"mindrend", {"axe/mindrend", "axe/mindrend", "axe/mindrend"}},
	{"mirror_shield", {"shield/large_shield", "shield/large_shield", "shield/large_shield"}},
	{"moonfall", {"mace/bloodrise", "mace/bloodrise", "mace/bloodrise"}},
	{"mosers_blessed_circle", {"shield/mosers_blessed_circle", "shield/mosers_blessed_circle", "shield/mosers_blessed_circle"}},
	{"nagelring", {"ring/ring", "ring/ring", "ring/ring"}},
	{"natures_peace", {"ring/ring", "ring/ring", "ring/ring"}},
	{"nethercrux", {"wand/yew_wand", "wand/yew_wand", "wand/yew_wand"}},
	{"nightmares_feast", {"pelt/spirit_mask", "pelt/spirit_mask", "pelt/spirit_mask"}},
	{"nightsmoke", {"belt/belt_m", "belt/belt_m", "belt/belt_m"}},
	{"nightwings_veil", {"helmet/great_helm", "helmet/great_helm", "helmet/great_helm"}},
	{"nokozan_relic", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"nords_tenderizer", {"club/felloak", "club/felloak", "club/felloak"}},
	{"nosferatus_coil", {"belt/light_belt", "belt/light_belt", "belt/light_belt"}},
	{"occultist", {"glove/light_gauntlets", "glove/light_gauntlets", "glove/light_gauntlets"}},
	{"odium", {"sword/flamberge", "sword/flamberge", "sword/flamberge"}},
	{"ondals_wisdom", {"staff/lazarus_spire", "staff/lazarus_spire", "staff/lazarus_spire"}},
	{"opalvein", {"ring/ring", "ring/ring", "ring/ring"}},
	{"ormus_robes", {"armor/quilted_armor", "armor/quilted_armor", "armor/quilted_armor"}},
	{"overlords_helm", {"helmet/bone_helm", "helmet/bone_helm", "helmet/bone_helm"}},
	{"peasent_crown", {"helmet/cap_hat", "helmet/cap_hat", "helmet/cap_hat"}},
	{"pelta_lunata", {"shield/pelta_lunata", "shield/pelta_lunata", "shield/pelta_lunata"}},
	{"piercerib", {"bow/piercerib", "bow/piercerib", "bow/piercerib"}},
	{"pierre_tombale_couant", {"polearm/poleaxe", "polearm/poleaxe", "polearm/poleaxe"}},
	{"plague_bearer", {"sword/plague_bearer", "sword/plague_bearer", "sword/plague_bearer"}},
	{"pluckeye", {"bow/short_bow", "bow/short_bow", "bow/short_bow"}},
	{"pompes_wrath", {"axe/mindrend", "axe/mindrend", "axe/mindrend"}},
	{"protectors_frost", {"../misc/body_part/fragment_cold", "../misc/body_part/fragment_cold", "../misc/body_part/fragment_cold"}},
	{"protectors_stone", {"../misc/body_part/fragment_physical", "../misc/body_part/fragment_physical", "../misc/body_part/fragment_physical"}},
	{"pullspite", {"bow/pullspite", "bow/pullspite", "bow/pullspite"}},
	{"purgatory", {"armor/light_plate", "armor/light_plate", "armor/light_plate"}},
	{"pus_spiter", {"bow/pus_spiter", "bow/pus_spiter", "bow/pus_spiter"}},
	{"que_hegans_wisdon", {"armor/light_plate", "armor/light_plate", "armor/light_plate"}},
	{"quetzalcoatl", {"pelt/hawk_helm", "pelt/hawk_helm", "pelt/hawk_helm"}},
	{"radimants_sphere", {"shield/the_ward", "shield/the_ward", "shield/the_ward"}},
	{"raekors_virtue", {"helmet/avenger_guard", "helmet/avenger_guard", "helmet/avenger_guard"}},
	{"rainbow_facet", {"gem/perfect_diamond", "gem/perfect_diamond", "gem/perfect_diamond"}},
	{"rakescar", {"axe/war_axe", "axe/war_axe", "axe/war_axe"}},
	{"ramfodder", {"quiver/bolts", "quiver/bolts", "quiver/bolts"}},
	{"rathma_trophy", {"charm/charm_small", "charm/charm_small", "charm/charm_small"}},
	{"rattlecage", {"armor/gothic_plate", "armor/gothic_plate", "armor/gothic_plate"}},
	{"raven_frost", {"ring/ring", "ring/ring", "ring/ring"}},
	{"ravenlore", {"pelt/falcon_mask", "pelt/falcon_mask", "pelt/falcon_mask"}},
	{"razoredge", {"axe/the_gnasher", "axe/the_gnasher", "axe/the_gnasher"}},
	{"razorswitch", {"staff/short_staff", "staff/short_staff", "staff/short_staff"}},
	{"razortail", {"belt/light_belt", "belt/light_belt", "belt/light_belt"}},
	{"razortine", {"spear/razortine", "spear/razortine", "spear/razortine"}},
	{"ribcracker", {"staff/long_staff", "staff/long_staff", "staff/long_staff"}},
	{"rimeraven", {"bow/long_bow", "bow/kuko_shakaku", "bow/long_bow"}},
	{"riphook", {"bow/hunters_bow", "bow/hunters_bow", "bow/hunters_bow"}},
	{"ripsaw", {"sword/flamberge", "sword/todesfaelle_flamme", "sword/flamberge"}},
	{"rixots_keen", {"sword/short_sword", "sword/short_sword", "sword/short_sword"}},
	{"rockfleece", {"armor/field_plate", "armor/field_plate", "armor/field_plate"}},
	{"rockstopper", {"helmet/rockstopper", "helmet/rockstopper", "helmet/rockstopper"}},
	{"rotting_fissure", {"charm/charm_large", "charm/charm_large", "charm/charm_large"}},
	{"runemaster", {"axe/double_axe", "axe/double_axe", "axe/double_axe"}},
	{"rusthandle", {"scepter/grand_scepter", "scepter/grand_scepter", "scepter/grand_scepter"}},
	{"sacred_totem", {"voodoo_head/zombie_head", "voodoo_head/zombie_head", "voodoo_head/zombie_head"}},
	{"sages_defiance", {"helmet/full_helm", "helmet/full_helm", "helmet/full_helm"}},
	{"sandstorm_trek", {"boot/heavy_boots", "boot/heavy_boots", "boot/heavy_boots"}},
	{"sankekurs_fall", {"shield/heraldic_shield", "shield/heraldic_shield", "shield/heraldic_shield"}},
	{"saracens_chance", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"schaefers_hammer", {"hammer/war_hammer", "hammer/war_hammer", "hammer/war_hammer"}},
	{"seraphs_hymn", {"amulet/amulet2", "amulet/amulet2", "amulet/amulet2"}},
	{"serpent_lord", {"staff/long_staff", "staff/long_staff", "staff/long_staff"}},
	{"shadowdancer", {"boot/plate_boots", "boot/plate_boots", "boot/plate_boots"}},
	{"shadowfang", {"sword/shadowfang", "sword/shadowfang", "sword/shadowfang"}},
	{"shadowkiller", {"h2h/shadowkiller", "h2h/shadowkiller", "h2h/shadowkiller"}},
	{"shaftstop", {"armor/chain_mail", "armor/chain_mail", "armor/chain_mail"}},
	{"shatterblade", {"knife/dirk", "knife/dirk", "knife/dirk"}},
	{"shatterhead", {"quiver/bolts", "quiver/bolts", "quiver/bolts"}},
	{"sigurds_staunch", {"belt/girdle_h", "belt/girdle_h", "belt/girdle_h"}},
	{"silkweave", {"boot/chain_boots", "boot/chain_boots", "boot/chain_boots"}},
	{"skin_of_the_flayerd_one", {"armor/hard_leather_armor", "armor/hard_leather_armor", "armor/hard_leather_armor"}},
	{"skin_of_the_vipermagi", {"armor/leather_armor", "armor/leather_armor", "armor/leather_armor"}},
	{"skorn", {"orb/sacred_globe", "orb/sacred_globe", "orb/sacred_globe"}},
	{"skullcollector", {"staff/skullcollector", "staff/skullcollector", "staff/skullcollector"}},
	{"skullders_ire", {"armor/splint_mail", "armor/splint_mail", "armor/splint_mail"}},
	{"skyfall", {"orb/clasped_orb", "orb/clasped_orb", "orb/clasped_orb"}},
	{"skystrike", {"bow/short_bow", "bow/short_bow", "bow/short_bow"}},
	{"skywarden", {"shield/crown_shield", "shield/crown_shield", "shield/crown_shield"}},
	{"sling", {"ring/ring", "ring/ring", "ring/ring"}},
	{"snakecord", {"belt/light_belt", "belt/light_belt", "belt/light_belt"}},
	{"snowclash", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
	{"soul_harvest", {"polearm/soul_harvest", "polearm/soul_harvest", "polearm/soul_harvest"}},
	{"souldrain", {"glove/bracers_m", "glove/bracers_m", "glove/bracers_m"}},
	{"soulfeast_tine", {"spear/soulfeast_tine", "spear/soulfeast_tine", "spear/soulfeast_tine"}},
	{"soulflay", {"sword/claymore", "sword/claymore", "sword/claymore"}},
	{"sparking_mail", {"armor/chain_mail", "armor/chain_mail", "armor/chain_mail"}},
	{"spectral_plate", {"armor/breast_plate", "armor/breast_plate", "armor/breast_plate"}},
	{"spellsteel", {"axe/broad_axe", "axe/broad_axe", "axe/broad_axe"}},
	{"spike_thorn", {"shield/swordback_hold", "shield/swordback_hold", "shield/swordback_hold"}},
	{"spineripper", {"knife/dagger", "knife/dagger", "knife/dagger"}},
	{"spire_of_honor", {"spear/pike", "spear/pike", "spear/pike"}},
	{"spirit_ward", {"shield/the_ward", "shield/the_ward", "shield/the_ward"}},
	{"spiritforge", {"armor/ring_mail", "armor/ring_mail", "armor/ring_mail"}},
	{"spiritkeeper", {"pelt/antlers", "pelt/antlers", "pelt/antlers"}},
	{"staff_of_kings", {"staff/staff_of_the_kings", "staff/staff_of_the_kings", "staff/staff_of_the_kings"}},
	{"stalkers_cull", {"h2h/claws", "h2h/claws", "h2h/claws"}},
	{"stealskull", {"helmet/coif_of_glory", "helmet/coif_of_glory", "helmet/coif_of_glory"}},
	{"steel_carapice", {"armor/full_plate_mail", "armor/full_plate_mail", "armor/full_plate_mail"}},
	{"steelclash", {"shield/steelclash", "shield/steelclash", "shield/steelclash"}},
	{"steeldriver", {"hammer/great_maul", "hammer/great_maul", "hammer/great_maul"}},
	{"steelgoad", {"polearm/voulge", "polearm/voulge", "polearm/voulge"}},
	{"steelpillar", {"spear/pike", "spear/pike", "spear/pike"}},
	{"steelrend", {"glove/gaunlets_h", "glove/gaunlets_h", "glove/gaunlets_h"}},
	{"steelshade", {"helmet/coif_of_glory", "helmet/coif_of_glory", "helmet/coif_of_glory"}},
	{"stone_crusher", {"hammer/war_hammer", "hammer/war_hammer", "hammer/war_hammer"}},
	{"stoneraven", {"spear/maiden_spear", "spear/maiden_spear", "spear/maiden_spear"}},
	{"stormchaser", {"shield/stormchaser", "shield/stormchaser", "shield/stormchaser"}},
	{"stormeye", {"scepter/war_scepter", "scepter/war_scepter", "scepter/war_scepter"}},
	{"stormguild", {"shield/stormguild", "shield/stormguild", "shield/stormguild"}},
	{"stormlash", {"mace/flail", "mace/flail", "mace/flail"}},
	{"stormrider", {"axe/stormrider", "axe/stormrider", "axe/stormrider"}},
	{"stormshield", {"shield/steelclash", "shield/steelclash", "shield/steelclash"}},
	{"stormspike", {"knife/stormspike", "knife/stormspike", "knife/stormspike"}},
	{"stormspire", {"polearm/war_scythe", "polearm/war_scythe", "polearm/war_scythe"}},
	{"stoutnail", {"club/stoutnail", "club/stoutnail", "club/stoutnail"}},
	{"string_of_ears", {"belt/sash_l", "belt/sash_l", "belt/sash_l"}},
	{"suicide_branch", {"wand/wand", "wand/wand", "wand/wand"}},
	{"super_khalim_flail", {"mace/super_khalim_flail", "mace/super_khalim_flail", "mace/super_khalim_flail"}},
	{"superkhalimflail", {"mace/super_khalim_flail", "mace/super_khalim_flail", "mace/super_khalim_flail"}},
	{"sureshrill_frost", {"mace/mace", "mace/mace", "mace/mace"}},
	{"swiftwind_needle", {"quiver/arrows", "quiver/arrows", "quiver/arrows"}},
	{"swordback_hold", {"shield/swordback_hold", "shield/swordback_hold", "shield/swordback_hold"}},
	{"swordguard", {"sword/the_patriarch", "sword/the_patriarch", "sword/the_patriarch"}},
	{"tarnhelm", {"helmet/skull_cap", "helmet/rockstopper", "helmet/skull_cap"}},
	{"tearhaunch", {"boot/plate_boots", "boot/plate_boots", "boot/plate_boots"}},
	{"tempest", {"orb/eagle_orb", "orb/eagle_orb", "orb/eagle_orb"}},
	{"templars_might", {"armor/victors_silk", "armor/victors_silk", "armor/victors_silk"}},
	{"the_atlantian", {"sword/war_sword", "sword/war_sword", "sword/war_sword"}},
	{"the_battlebranch", {"polearm/poleaxe", "polearm/poleaxe", "polearm/poleaxe"}},
	{"the_cats_eye", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"the_centurion", {"armor/hard_leather_armor", "armor/hard_leather_armor", "armor/hard_leather_armor"}},
	{"the_chieftan", {"axe/the_chieftan", "axe/the_chieftan", "axe/the_chieftan"}},
	{"the_cranium_basher", {"hammer/great_maul", "hammer/the_gavel_of_pain", "hammer/great_maul"}},
	{"the_diggler", {"knife/dirk", "knife/dirk", "knife/dirk"}},
	{"the_dragon_chang", {"spear/spear", "spear/spear", "spear/spear"}},
	{"the_eye_of_etlich", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"the_face_of_horror", {"helmet/mask", "helmet/mask", "helmet/mask"}},
	{"the_fetid_sprinkler", {"scepter/grand_scepter", "scepter/grand_scepter", "scepter/grand_scepter"}},
	{"the_gavel_of_pain", {"hammer/the_gavel_of_pain", "hammer/the_gavel_of_pain", "hammer/the_gavel_of_pain"}},
	{"the_generals_tan_do_li_ga", {"mace/flail", "mace/flail", "mace/flail"}},
	{"the_gladiators_bane", {"armor/studded_leather", "armor/ironpelt", "armor/studded_leather"}},
	{"the_gnasher", {"axe/the_gnasher", "axe/the_gnasher", "axe/the_gnasher"}},
	{"the_grandfather", {"sword/the_patriarch", "sword/the_patriarch", "sword/the_patriarch"}},
	{"the_grim_reaper", {"polearm/war_scythe", "polearm/war_scythe", "polearm/war_scythe"}},
	{"the_hand_of_broc", {"glove/gloves_l", "glove/gloves_l", "glove/gloves_l"}},
	{"the_humongous", {"axe/giant_axe", "axe/the_minataur", "axe/giant_axe"}},
	{"the_impaler", {"spear/spear", "spear/spear", "spear/spear"}},
	{"the_iron_jang_bong", {"staff/war_staff", "staff/skullcollector", "staff/war_staff"}},
	{"the_jade_tan_do", {"knife/the_jade_tan_do", "knife/the_jade_tan_do", "knife/the_jade_tan_do"}},
	{"the_mahim_oak_curio", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"the_meat_scraper", {"polearm/bardiche", "polearm/bardiche", "polearm/bardiche"}},
	{"the_minataur", {"axe/the_minataur", "axe/the_minataur", "axe/the_minataur"}},
	{"the_oculus", {"orb/dragon_stone", "orb/dragon_stone", "orb/dragon_stone"}},
	{"the_patriarch", {"sword/the_patriarch", "sword/the_patriarch", "sword/the_patriarch"}},
	{"the_reapers_toll", {"polearm/scythe", "polearm/scythe", "polearm/scythe"}},
	{"the_reedeemer", {"scepter/scepter", "scepter/scepter", "scepter/scepter"}},
	{"the_rising_sun", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"the_salamander", {"staff/battle_staff", "staff/battle_staff", "staff/battle_staff"}},
	{"the_scalper", {"axe/throwing_axe", "axe/throwing_axe", "axe/throwing_axe"}},
	{"the_spirit_shroud", {"armor/quilted_armor", "armor/quilted_armor", "armor/quilted_armor"}},
	{"the_stone_of_jordan", {"ring/ring", "ring/ring", "ring/ring"}},
	{"the_tannr_gorerod", {"spear/pike", "spear/pike", "spear/pike"}},
	{"the_third_eye", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"the_vile_husk", {"sword/kinemils_awl", "sword/kinemils_awl", "sword/kinemils_awl"}},
	{"the_ward", {"shield/the_ward", "shield/the_ward", "shield/the_ward"}},
	{"thudergods_vigor", {"belt/girdle_h", "belt/girdle_h", "belt/girdle_h"}},
	{"thunderstroke", {"javelin/maiden_javelin", "javelin/maiden_javelin", "javelin/maiden_javelin"}},
	{"tiamats_rebuke", {"shield/steelclash", "shield/steelclash", "shield/steelclash"}},
	{"titangrip", {"glove/gloves_l", "glove/gloves_l", "glove/gloves_l"}},
	{"titans_revenge", {"javelin/maiden_javelin", "javelin/maiden_javelin", "javelin/maiden_javelin"}},
	{"todesfaelle_flamme", {"sword/todesfaelle_flamme", "sword/todesfaelle_flamme", "sword/todesfaelle_flamme"}},
	{"tomb_reaver", {"polearm/poleaxe", "polearm/poleaxe", "polearm/poleaxe"}},
	{"tombsong", {"quiver/arrows", "quiver/arrows", "quiver/arrows"}},
	{"toothrow", {"armor/field_plate", "armor/field_plate", "armor/field_plate"}},
	{"treads_of_cthon", {"boot/chain_boots", "boot/chain_boots", "boot/chain_boots"}},
	{"true_silver", {"javelin/maiden_javelin", "javelin/maiden_javelin", "javelin/maiden_javelin"}},
	{"twitchthroe", {"armor/studded_leather", "armor/ironpelt", "armor/studded_leather"}},
	{"tyraels_might", {"armor/victors_silk", "armor/victors_silk", "armor/victors_silk"}},
	{"uldyssians_awakening", {"spear/spetum", "spear/spetum", "spear/spetum"}},
	{"umbral_disk", {"shield/umbral_disk", "shield/umbral_disk", "shield/umbral_disk"}},
	{"umes_lament", {"wand/grim_wand", "wand/blackhand_key", "wand/grim_wand"}},
	{"undead_crown", {"helmet/crown", "helmet/crown_of_thieves", "helmet/crown"}},
	{"unique_warlock_helm", {"helmet/unique_warlock_helm", "helmet/unique_warlock_helm", "helmet/unique_warlock_helm"}},
	{"valkiry_wing", {"helmet/great_helm", "helmet/great_helm", "helmet/great_helm"}},
	{"vampiregaze", {"helmet/wormskull", "helmet/wormskull", "helmet/wormskull"}},
	{"veil_of_steel", {"helmet/great_helm", "helmet/great_helm", "helmet/great_helm"}},
	{"venom_grip", {"glove/gloves_l", "glove/gloves_l", "glove/gloves_l"}},
	{"venomsward", {"armor/breast_plate", "armor/breast_plate", "armor/breast_plate"}},
	{"verdugos_hearty_cord", {"belt/belt_m", "belt/belt_m", "belt/belt_m"}},
	{"victors_silk", {"armor/victors_silk", "armor/victors_silk", "armor/victors_silk"}},
	{"viperfork", {"spear/brandistock", "spear/soulfeast_tine", "spear/brandistock"}},
	{"visceratuant", {"shield/pelta_lunata", "shield/pelta_lunata", "shield/pelta_lunata"}},
	{"wall_of_the_eyeless", {"shield/wall_of_the_eyeless", "shield/wall_of_the_eyeless", "shield/wall_of_the_eyeless"}},
	{"war_bonnet", {"helmet/war_bonnet", "helmet/war_bonnet", "helmet/war_bonnet"}},
	{"warlords_trust", {"axe/large_axe", "axe/large_axe", "axe/large_axe"}},
	{"warpspear", {"staff/battle_staff", "staff/battle_staff", "staff/battle_staff"}},
	{"warrivs_warder", {"shield/buckler", "shield/buckler", "shield/buckler"}},
	{"warshrike", {"knife/warshrike", "knife/warshrike", "knife/warshrike"}},
	{"wartraveler", {"boot/light_plate_boots", "boot/light_plate_boots", "boot/light_plate_boots"}},
	{"waterwalk", {"boot/heavy_boots", "boot/heavy_boots", "boot/heavy_boots"}},
	{"whichwild_string", {"bow/whichwild_string", "bow/whichwild_string", "bow/whichwild_string"}},
	{"whispering_mirage", {"h2h/hatchet_hands", "h2h/hatchet_hands", "h2h/hatchet_hands"}},
	{"widowmaker", {"bow/hellclap", "bow/hellclap", "bow/hellclap"}},
	{"wildspeaker", {"helmet/fanged_helm", "helmet/fanged_helm", "helmet/fanged_helm"}},
	{"windforce", {"bow/long_war_bow", "bow/long_war_bow", "bow/long_war_bow"}},
	{"windhammer", {"hammer/maul", "hammer/maul", "hammer/maul"}},
	{"wisp", {"ring/ring", "ring/ring", "ring/ring"}},
	{"witherstring", {"bow/hunters_bow", "bow/hunters_bow", "bow/hunters_bow"}},
	{"wizardspike", {"knife/dagger", "knife/dagger", "knife/dagger"}},
	{"wizendraw", {"bow/long_battle_bow", "bow/long_battle_bow", "bow/long_battle_bow"}},
	{"woestave", {"polearm/halberd", "polearm/halberd", "polearm/halberd"}},
	{"wolfhowl", {"helmet/fanged_helm", "helmet/fanged_helm", "helmet/fanged_helm"}},
	{"wormskull", {"helmet/wormskull", "helmet/wormskull", "helmet/wormskull"}},
	{"wraithflight", {"javelin/glaive", "javelin/glaive", "javelin/glaive"}},
	{"wraithskin", {"armor/ring_mail", "armor/ring_mail", "armor/ring_mail"}},
	{"wraithstep", {"boot/light_plate_boots", "boot/light_plate_boots", "boot/light_plate_boots"}},
	{"zakarums_hand", {"scepter/scepter", "scepter/scepter", "scepter/scepter"}},
	{"zeraes_resolve", {"spear/maiden_pike", "spear/maiden_pike", "spear/maiden_pike"}},
};

inline constexpr NamedArt SetArt[] = {
	{"aldurs_advance", {"boot/light_plate_boots", "boot/light_plate_boots", "boot/light_plate_boots"}},
	{"aldurs_deception", {"armor/full_plate_mail", "armor/full_plate_mail", "armor/full_plate_mail"}},
	{"aldurs_gauntlet", {"mace/bloodrise", "mace/bloodrise", "mace/bloodrise"}},
	{"aldurs_stony_gaze", {"pelt/antlers", "pelt/antlers", "pelt/antlers"}},
	{"angelic_halo", {"ring/ring", "ring/ring", "ring/ring"}},
	{"angelic_mantle", {"armor/ring_mail", "armor/ring_mail", "armor/ring_mail"}},
	{"angelic_sickle", {"sword/krintizs_skewer", "sword/krintizs_skewer", "sword/krintizs_skewer"}},
	{"angelic_wings", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"arcannas_deathwand", {"staff/war_staff", "staff/war_staff", "staff/war_staff"}},
	{"arcannas_flesh", {"armor/light_plate", "armor/light_plate", "armor/light_plate"}},
	{"arcannas_head", {"helmet/skull_cap", "helmet/skull_cap", "helmet/skull_cap"}},
	{"arcannas_sign", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"arctic_binding", {"belt/light_belt", "belt/light_belt", "belt/light_belt"}},
	{"arctic_furs", {"armor/quilted_armor", "armor/quilted_armor", "armor/quilted_armor"}},
	{"arctic_horn", {"bow/hellclap", "bow/hellclap", "bow/hellclap"}},
	{"arctic_mitts", {"glove/light_gauntlets", "glove/light_gauntlets", "glove/light_gauntlets"}},
	{"banes_authority", {"belt/light_belt", "belt/light_belt", "belt/light_belt"}},
	{"banes_oathmaker", {"knife/banes_spire", "knife/banes_spire", "knife/banes_spire"}},
	{"banes_wraithskin", {"armor/hard_leather_armor", "armor/hard_leather_armor", "armor/hard_leather_armor"}},
	{"berserkers_hatchet", {"axe/double_axe", "axe/double_axe", "axe/double_axe"}},
	{"berserkers_hauberk", {"armor/splint_mail", "armor/splint_mail", "armor/splint_mail"}},
	{"berserkers_headgear", {"helmet/coif_of_glory", "helmet/coif_of_glory", "helmet/coif_of_glory"}},
	{"bul_kathos_death_band", {"ring/ring", "ring/ring", "ring/ring"}},
	{"bul_kathos_sacred_charge", {"sword/the_patriarch", "sword/the_patriarch", "sword/the_patriarch"}},
	{"bul_kathos_tribal_guardian", {"sword/war_sword", "sword/war_sword", "sword/war_sword"}},
	{"cathans_mesh", {"armor/chain_mail", "armor/chain_mail", "armor/chain_mail"}},
	{"cathans_rule", {"staff/battle_staff", "staff/battle_staff", "staff/battle_staff"}},
	{"cathans_seal", {"ring/ring", "ring/ring", "ring/ring"}},
	{"cathans_sigil", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"cathans_visage", {"helmet/mask", "helmet/mask", "helmet/mask"}},
	{"civerbs_cudgel", {"scepter/grand_scepter", "scepter/grand_scepter", "scepter/grand_scepter"}},
	{"civerbs_icon", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"civerbs_ward", {"shield/stormguild", "shield/stormguild", "shield/stormguild"}},
	{"cleglaws_claw", {"shield/umbral_disk", "shield/umbral_disk", "shield/umbral_disk"}},
	{"cleglaws_pincers", {"glove/bracers_m", "glove/bracers_m", "glove/bracers_m"}},
	{"cleglaws_tooth", {"sword/hellplague", "sword/hellplague", "sword/hellplague"}},
	{"cow_kings_hide", {"armor/studded_leather", "armor/studded_leather", "armor/studded_leather"}},
	{"cow_kings_hoofs", {"boot/heavy_boots", "boot/heavy_boots", "boot/heavy_boots"}},
	{"cow_kings_horns", {"helmet/cap_hat", "helmet/cap_hat", "helmet/cap_hat"}},
	{"credendum", {"belt/belt_m", "belt/belt_m", "belt/belt_m"}},
	{"dangoons_teaching", {"mace/dangoons_teaching", "mace/dangoons_teaching", "mace/dangoons_teaching"}},
	{"deaths_guard", {"belt/sash_l", "belt/sash_l", "belt/sash_l"}},
	{"deaths_hand", {"glove/gloves_l", "glove/gloves_l", "glove/gloves_l"}},
	{"deaths_touch", {"sword/war_sword", "sword/war_sword", "sword/war_sword"}},
	{"griswolds_heart", {"armor/corpsemourn", "armor/corpsemourn", "armor/corpsemourn"}},
	{"griswolds_honor", {"shield/crown_shield", "shield/crown_shield", "shield/crown_shield"}},
	{"griswolds_valor", {"helmet/crown", "helmet/crown", "helmet/crown"}},
	{"griswoldss_redemption", {"scepter/war_scepter", "scepter/war_scepter", "scepter/war_scepter"}},
	{"guillaumes_face", {"helmet/great_helm", "helmet/great_helm", "helmet/great_helm"}},
	{"haemosus_adament", {"armor/haemosus_adament", "armor/haemosus_adament", "armor/haemosus_adament"}},
	{"heavens_taebaek", {"shield/heavens_taebaek", "shield/heavens_taebaek", "shield/heavens_taebaek"}},
	{"horazons_countenance", {"helmet/horazons_countenance", "helmet/horazons_countenance", "helmet/horazons_countenance"}},
	{"horazons_dominion", {"armor/splint_mail", "armor/splint_mail", "armor/splint_mail"}},
	{"horazons_hold", {"glove/gloves_l", "glove/gloves_l", "glove/gloves_l"}},
	{"horazons_legacy", {"boot/light_plate_boots", "boot/light_plate_boots", "boot/light_plate_boots"}},
	{"horazons_secrets", {"grimoires/ars_torbaalos", "grimoires/ars_torbaalos", "grimoires/ars_torbaalos"}},
	{"hsarus_iron_fist", {"shield/pelta_lunata", "shield/pelta_lunata", "shield/pelta_lunata"}},
	{"hsarus_iron_heel", {"boot/chain_boots", "boot/chain_boots", "boot/chain_boots"}},
	{"hsarus_iron_stay", {"belt/belt_m", "belt/belt_m", "belt/belt_m"}},
	{"hwanins_justice", {"polearm/voulge", "polearm/voulge", "polearm/voulge"}},
	{"hwanins_refuge", {"armor/scale_mail", "armor/scale_mail", "armor/scale_mail"}},
	{"hwanins_seal", {"belt/belt_m", "belt/belt_m", "belt/belt_m"}},
	{"hwanins_splendor", {"helmet/crown_of_thieves", "helmet/crown_of_thieves", "helmet/crown_of_thieves"}},
	{"immortal_kings_detail", {"belt/girdle_h", "belt/girdle_h", "belt/girdle_h"}},
	{"immortal_kings_forge", {"glove/gaunlets_h", "glove/gaunlets_h", "glove/gaunlets_h"}},
	{"immortal_kings_pillar", {"boot/plate_boots", "boot/plate_boots", "boot/plate_boots"}},
	{"immortal_kings_soul_cage", {"armor/victors_silk", "armor/victors_silk", "armor/victors_silk"}},
	{"immortal_kings_soul_cage_", {"armor/victors_silk", "armor/victors_silk", "armor/victors_silk"}},
	{"immortal_kings_stone_crusher", {"hammer/maul", "hammer/maul", "hammer/maul"}},
	{"immortal_kings_will", {"helmet/avenger_guard", "helmet/avenger_guard", "helmet/avenger_guard"}},
	{"infernal_cranium", {"helmet/war_bonnet", "helmet/war_bonnet", "helmet/war_bonnet"}},
	{"infernal_sign", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
	{"infernal_spire", {"knife/dagger", "knife/dagger", "knife/dagger"}},
	{"infernal_torch", {"wand/grim_wand", "wand/grim_wand", "wand/grim_wand"}},
	{"irathas_coil", {"helmet/crown", "helmet/crown", "helmet/crown"}},
	{"irathas_collar", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"irathas_cord", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
	{"irathas_cuff", {"glove/light_gauntlets", "glove/light_gauntlets", "glove/light_gauntlets"}},
	{"isenharts_case", {"armor/breast_plate", "armor/breast_plate", "armor/breast_plate"}},
	{"isenharts_horns", {"helmet/duskdeep", "helmet/duskdeep", "helmet/duskdeep"}},
	{"isenharts_lightbrand", {"sword/griswolds_edge", "sword/griswolds_edge", "sword/griswolds_edge"}},
	{"isenharts_parry", {"shield/the_ward", "shield/the_ward", "shield/the_ward"}},
	{"laying_of_hands", {"glove/gloves_l", "glove/gloves_l", "glove/gloves_l"}},
	{"magnus_skin", {"glove/heavy_gloves", "glove/heavy_gloves", "glove/heavy_gloves"}},
	{"mavinas_caster", {"bow/reflex_bow", "bow/reflex_bow", "bow/reflex_bow"}},
	{"mavinas_embrace", {"armor/field_plate", "armor/field_plate", "armor/field_plate"}},
	{"mavinas_icy_clutch", {"glove/light_gauntlets", "glove/light_gauntlets", "glove/light_gauntlets"}},
	{"mavinas_tenet", {"belt/light_belt", "belt/light_belt", "belt/light_belt"}},
	{"mavinas_true_sight", {"circlet/diadem", "circlet/diadem", "circlet/diadem"}},
	{"mc_auleys_paragon", {"helmet/war_bonnet", "helmet/war_bonnet", "helmet/war_bonnet"}},
	{"mc_auleys_riprap", {"boot/heavy_boots", "boot/heavy_boots", "boot/heavy_boots"}},
	{"mc_auleys_superstition", {"wand/gravenspine", "wand/gravenspine", "wand/gravenspine"}},
	{"mc_auleys_taboo", {"glove/heavy_gloves", "glove/heavy_gloves", "glove/heavy_gloves"}},
	{"mcauleys_paragon", {"helmet/cap_hat", "helmet/cap_hat", "helmet/cap_hat"}},
	{"mcauleys_riprap", {"boot/heavy_boots", "boot/heavy_boots", "boot/heavy_boots"}},
	{"mcauleys_superstition", {"wand/bone_wand", "wand/bone_wand", "wand/bone_wand"}},
	{"mcauleys_taboo", {"glove/heavy_gloves", "glove/heavy_gloves", "glove/heavy_gloves"}},
	{"milabregas_diadem", {"helmet/crown", "helmet/crown", "helmet/crown"}},
	{"milabregas_orb", {"shield/steelclash", "shield/steelclash", "shield/steelclash"}},
	{"milabregas_robe", {"armor/victors_silk", "armor/victors_silk", "armor/victors_silk"}},
	{"milabregas_rod", {"scepter/war_scepter", "scepter/war_scepter", "scepter/war_scepter"}},
	{"najs_circlet", {"circlet/circlet", "circlet/circlet", "circlet/circlet"}},
	{"najs_light_plate", {"armor/plate_mail", "armor/plate_mail", "armor/plate_mail"}},
	{"najs_puzzler", {"staff/lazarus_spire", "staff/lazarus_spire", "staff/lazarus_spire"}},
	{"natalyas_mark", {"h2h/natalyas_mark", "h2h/natalyas_mark", "h2h/natalyas_mark"}},
	{"natalyas_shadow", {"armor/scale_mail", "armor/scale_mail", "armor/scale_mail"}},
	{"natalyas_soul", {"boot/chain_boots", "boot/chain_boots", "boot/chain_boots"}},
	{"natalyas_totem", {"helmet/wormskull", "helmet/wormskull", "helmet/wormskull"}},
	{"ondals_almighty", {"helmet/ondals_almighty", "helmet/ondals_almighty", "helmet/ondals_almighty"}},
	{"rite_of_passage", {"boot/leather_boots", "boot/leather_boots", "boot/leather_boots"}},
	{"sazabis_cobalt_redeemer", {"sword/hellplague", "sword/hellplague", "sword/hellplague"}},
	{"sazabis_ghost_liberator", {"armor/splint_mail", "armor/splint_mail", "armor/splint_mail"}},
	{"sazabis_mental_sheath", {"helmet/duskdeep", "helmet/duskdeep", "helmet/duskdeep"}},
	{"sigons_gage", {"glove/gaunlets_h", "glove/gaunlets_h", "glove/gaunlets_h"}},
	{"sigons_guard", {"shield/bverrit_keep", "shield/bverrit_keep", "shield/bverrit_keep"}},
	{"sigons_sabot", {"boot/plate_boots", "boot/plate_boots", "boot/plate_boots"}},
	{"sigons_shelter", {"armor/gothic_plate", "armor/gothic_plate", "armor/gothic_plate"}},
	{"sigons_visor", {"helmet/great_helm", "helmet/great_helm", "helmet/great_helm"}},
	{"sigons_wrap", {"belt/girdle_h", "belt/girdle_h", "belt/girdle_h"}},
	{"spiritual_custodian", {"armor/quilted_armor", "armor/quilted_armor", "armor/quilted_armor"}},
	{"tal_rashas_adjudication", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"tal_rashas_fire_spun_cloth", {"belt/belt_m", "belt/belt_m", "belt/belt_m"}},
	{"tal_rashas_horadric_crest", {"helmet/mask", "helmet/mask", "helmet/mask"}},
	{"tal_rashas_howling_wind", {"armor/gothic_plate", "armor/gothic_plate", "armor/gothic_plate"}},
	{"tal_rashas_lidless_eye", {"orb/dragon_stone", "orb/dragon_stone", "orb/dragon_stone"}},
	{"tancreds_crowbill", {"axe/mindrend", "axe/mindrend", "axe/mindrend"}},
	{"tancreds_hobnails", {"boot/leather_boots", "boot/leather_boots", "boot/leather_boots"}},
	{"tancreds_skull", {"helmet/wormskull", "helmet/wormskull", "helmet/wormskull"}},
	{"tancreds_spine", {"armor/goldskin", "armor/goldskin", "armor/goldskin"}},
	{"tancreds_weird", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"telling_of_beads", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"trang_ouls_claws", {"glove/bracers_m", "glove/bracers_m", "glove/bracers_m"}},
	{"trang_ouls_girth", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
	{"trang_ouls_guise", {"helmet/wormskull", "helmet/wormskull", "helmet/wormskull"}},
	{"trang_ouls_scales", {"armor/full_plate_mail", "armor/full_plate_mail", "armor/full_plate_mail"}},
	{"trang_ouls_wing", {"voodoo_head/gargoyle_head", "voodoo_head/gargoyle_head", "voodoo_head/gargoyle_head"}},
	{"vidalas_ambush", {"armor/leather_armor", "armor/leather_armor", "armor/leather_armor"}},
	{"vidalas_barb", {"bow/long_battle_bow", "bow/long_battle_bow", "bow/long_battle_bow"}},
	{"vidalas_fetlock", {"boot/light_plate_boots", "boot/light_plate_boots", "boot/light_plate_boots"}},
	{"vidalas_snare", {"amulet/amulet", "amulet/amulet", "amulet/amulet"}},
	{"warlords_authority", {"belt/girdle_h", "belt/girdle_h", "belt/girdle_h"}},
	{"warlords_conquest", {"glove/gaunlets_h", "glove/gaunlets_h", "glove/gaunlets_h"}},
	{"warlords_crushers", {"boot/plate_boots", "boot/plate_boots", "boot/plate_boots"}},
	{"warlords_lust", {"helmet/great_helm", "helmet/great_helm", "helmet/great_helm"}},
	{"warlords_mantle", {"armor/full_plate_mail", "armor/full_plate_mail", "armor/full_plate_mail"}},
	{"wihtstans_guard", {"shield/mosers_blessed_circle", "shield/mosers_blessed_circle", "shield/mosers_blessed_circle"}},
	{"wilhelms_pride", {"belt/heavy_belt", "belt/heavy_belt", "belt/heavy_belt"}},
};

inline constexpr CodeArt BaseArt[] = {
	{0x2030316d, 0, "misc", "pd2/cartoicon_gold_23"},  // m10
	{0x20303172, 0, "misc", "rune/thul_rune"},  // r10
	{0x2030326d, 0, "misc", "pd2/cartoicon_white_06"},  // m20
	{0x20303272, 0, "misc", "rune/lem_rune"},  // r20
	{0x2030336d, 0, "misc", "pd2/cartoicon_red_50"},  // m30
	{0x20303372, 0, "misc", "rune/ber_rune"},  // r30
	{0x2030346d, 0, "misc", "pd2/cartoicon_red_60"},  // m40
	{0x20306963, 0, "armor", "circlet/circlet"},  // ci0
	{0x2031306d, 0, "misc", "pd2/cartoicon_white_09"},  // m01
	{0x20313072, 0, "misc", "rune/el_rune"},  // r01
	{0x2031316d, 0, "misc", "pd2/cartoicon_red_42"},  // m11
	{0x20313172, 0, "misc", "rune/amn_rune"},  // r11
	{0x2031326d, 0, "misc", "pd2/cartoicon_gold_26"},  // m21
	{0x20313272, 0, "misc", "rune/pul_rune"},  // r21
	{0x2031336d, 0, "misc", "pd2/cartoicon_red_51"},  // m31
	{0x20313372, 0, "misc", "rune/jah_rune"},  // r31
	{0x20316162, 0, "armor", "helmet/jawbone_cap"},  // ba1
	{0x20316170, 0, "armor", "shield/targe"},  // pa1
	{0x20316175, 0, "misc", "shard/talics_anguish"},  // ua1
	{0x20316177, 0, "armor", "grimoires/oldbook"},  // wa1
	{0x20316178, 0, "misc", "shard/mote_of_anguish"},  // xa1
	{0x2031626f, 0, "weapon", "orb/eagle_orb"},  // ob1
	{0x2031656e, 0, "armor", "voodoo_head/preserved_head"},  // ne1
	{0x20316671, 0, "weapon", "mace/khalim_flail"},  // qf1
	{0x20316963, 0, "armor", "circlet/coronet"},  // ci1
	{0x20316b70, 0, "misc", "pd2/terkey"},  // pk1
	{0x20316d61, 0, "weapon", "bow/stag_bow"},  // am1
	{0x20316d63, 0, "misc", "charm/charm_small"},  // cm1
	{0x20316d75, 0, "misc", "body_part/fragment_cold"},  // um1
	{0x20317068, 0, "misc", "potion/lesser_healing_potion"},  // hp1
	{0x2031706d, 0, "misc", "potion/lesser_mana_potion"},  // mp1
	{0x20317264, 0, "armor", "pelt/wolf_head"},  // dr1
	{0x20317274, 0, "misc", "quest/scroll_of_horadric_quest_info"},  // tr1
	{0x2032306d, 0, "misc", "pd2/cartoicon_gold_28"},  // m02
	{0x20323072, 0, "misc", "rune/eld_rune"},  // r02
	{0x2032316d, 0, "misc", "pd2/cartoicon_red_48"},  // m12
	{0x20323172, 0, "misc", "rune/sol_rune"},  // r12
	{0x2032326d, 0, "misc", "pd2/cartoicon_red_45"},  // m22
	{0x20323272, 0, "misc", "rune/um_rune"},  // r22
	{0x2032336d, 0, "misc", "pd2/cartoicon_red_52"},  // m32
	{0x20323372, 0, "misc", "rune/cham_rune"},  // r32
	{0x20326162, 0, "armor", "helmet/fanged_helm"},  // ba2
	{0x20326170, 0, "armor", "shield/rondache"},  // pa2
	{0x20326175, 0, "misc", "shard/korlics_pain"},  // ua2
	{0x20326177, 0, "armor", "grimoires/tome_book"},  // wa2
	{0x20326178, 0, "misc", "shard/mote_of_pain"},  // xa2
	{0x2032626f, 0, "weapon", "orb/sacred_globe"},  // ob2
	{0x2032656e, 0, "armor", "voodoo_head/zombie_head"},  // ne2
	{0x20326671, 0, "weapon", "mace/super_khalim_flail"},  // qf2
	{0x20326963, 1, "armor", "circlet/tiara"},  // ci2
	{0x20326b70, 0, "misc", "pd2/hatkey"},  // pk2
	{0x20326d61, 0, "weapon", "bow/reflex_bow"},  // am2
	{0x20326d63, 0, "misc", "charm/charm_medium"},  // cm2
	{0x20326d75, 0, "misc", "body_part/fragment_magic"},  // um2
	{0x20327068, 0, "misc", "potion/light_healing_potion"},  // hp2
	{0x2032706d, 0, "misc", "potion/light_mana_potion"},  // mp2
	{0x20327264, 0, "armor", "pelt/hawk_helm"},  // dr2
	{0x20327274, 0, "misc", "quest/bark_scroll"},  // tr2
	{0x20327363, 0, "misc", "charm/charm_large"},  // cs2
	{0x2033306d, 0, "misc", "pd2/cartoicon_white_03"},  // m03
	{0x20333072, 0, "misc", "rune/tir_rune"},  // r03
	{0x2033316d, 0, "misc", "pd2/cartoicon_white_04"},  // m13
	{0x20333172, 0, "misc", "rune/shael_rune"},  // r13
	{0x2033326d, 0, "misc", "pd2/cartoicon_white_07"},  // m23
	{0x20333272, 0, "misc", "rune/mal_rune"},  // r23
	{0x20333364, 0, "weapon", "knife/decoy_dagger"},  // d33
	{0x20333367, 0, "weapon", "knife/gidbinn"},  // g33
	{0x2033336d, 0, "misc", "pd2/cartoicon_red_53"},  // m33
	{0x20333372, 0, "misc", "rune/zod_rune"},  // r33
	{0x20336162, 0, "armor", "helmet/horned_helm"},  // ba3
	{0x20336170, 0, "armor", "shield/heraldic_shield"},  // pa3
	{0x20336175, 0, "misc", "shard/madawcs_ire"},  // ua3
	{0x20336177, 0, "armor", "grimoires/codex"},  // wa3
	{0x20336178, 0, "misc", "shard/mote_of_hatred"},  // xa3
	{0x2033626f, 0, "weapon", "orb/smoked_sphere"},  // ob3
	{0x2033656e, 0, "armor", "voodoo_head/unraveller_head"},  // ne3
	{0x20336963, 2, "armor", "circlet/diadem"},  // ci3
	{0x20336b70, 0, "misc", "key/mephisto_key"},  // pk3
	{0x20336d61, 0, "weapon", "spear/maiden_spear"},  // am3
	{0x20336d63, 0, "misc", "charm/charm_large"},  // cm3
	{0x20336d75, 0, "misc", "body_part/fragment_lightning"},  // um3
	{0x20337068, 0, "misc", "potion/healing_potion2"},  // hp3
	{0x2033706d, 0, "misc", "potion/mana_potion2"},  // mp3
	{0x20337264, 0, "armor", "pelt/antlers"},  // dr3
	{0x2034306d, 0, "misc", "pd2/cartoicon_white_10"},  // m04
	{0x20343072, 0, "misc", "rune/nef_rune"},  // r04
	{0x2034316d, 0, "misc", "pd2/cartoicon_red_47"},  // m14
	{0x20343172, 0, "misc", "rune/dol_rune"},  // r14
	{0x2034326d, 0, "misc", "pd2/cartoicon_white_08"},  // m24
	{0x20343272, 0, "misc", "rune/ist_rune"},  // r24
	{0x20343367, 0, "misc", "quest/gold_bird"},  // g34
	{0x2034336a, 0, "misc", "quest/jade_figurine"},  // j34
	{0x2034336d, 0, "misc", "pd2/cartoicon_red_54"},  // m34
	{0x20346162, 0, "armor", "helmet/assault_helmet"},  // ba4
	{0x20346170, 0, "armor", "shield/aerin_shield"},  // pa4
	{0x20346175, 0, "misc", "shard/bulkathos_nightmare"},  // ua4
	{0x20346177, 0, "armor", "grimoires/compendium"},  // wa4
	{0x20346178, 0, "misc", "shard/mote_of_terror"},  // xa4
	{0x2034626f, 0, "weapon", "orb/clasped_orb"},  // ob4
	{0x2034656e, 0, "armor", "voodoo_head/gargoyle_head"},  // ne4
	{0x20346d61, 0, "weapon", "spear/maiden_pike"},  // am4
	{0x20346d75, 0, "misc", "body_part/fragment_fire"},  // um4
	{0x20347068, 0, "misc", "potion/strong_healing_potion"},  // hp4
	{0x2034706d, 0, "misc", "potion/strong_mana_potion"},  // mp4
	{0x20347264, 0, "armor", "pelt/falcon_mask"},  // dr4
	{0x2035306d, 0, "misc", "pd2/cartoicon_gold_27"},  // m05
	{0x20353072, 0, "misc", "rune/eth_rune"},  // r05
	{0x2035316d, 0, "misc", "pd2/cartoicon_gold_25"},  // m15
	{0x20353172, 0, "misc", "rune/hel_rune"},  // r15
	{0x2035326d, 0, "misc", "pd2/cartoicon_gold_21"},  // m25
	{0x20353272, 0, "misc", "rune/gul_rune"},  // r25
	{0x2035336d, 0, "misc", "pd2/cartoicon_red_55"},  // m35
	{0x20356162, 0, "armor", "helmet/avenger_guard"},  // ba5
	{0x20356170, 0, "armor", "shield/crown_shield"},  // pa5
	{0x20356175, 0, "misc", "shard/worusks_end"},  // ua5
	{0x20356177, 0, "armor", "grimoires/grimoire"},  // wa5
	{0x20356178, 0, "misc", "shard/mote_of_destruction"},  // xa5
	{0x2035626f, 0, "weapon", "orb/dragon_stone"},  // ob5
	{0x2035656e, 0, "armor", "voodoo_head/demon_head"},  // ne5
	{0x20356d61, 0, "weapon", "javelin/maiden_javelin"},  // am5
	{0x20356d75, 0, "misc", "body_part/fragment_physical"},  // um5
	{0x20357068, 0, "misc", "potion/greater_healing_potion"},  // hp5
	{0x2035706d, 0, "misc", "potion/greater_mana_potion"},  // mp5
	{0x20357264, 0, "armor", "pelt/spirit_mask"},  // dr5
	{0x2036306d, 0, "misc", "pd2/cartoicon_white_01"},  // m06
	{0x20363072, 0, "misc", "rune/ith_rune"},  // r06
	{0x2036316d, 0, "misc", "pd2/cartoicon_white_05"},  // m16
	{0x20363172, 0, "misc", "rune/io_rune"},  // r16
	{0x2036326d, 0, "misc", "pd2/cartoicon_white_12"},  // m26
	{0x20363272, 0, "misc", "rune/vex_rune"},  // r26
	{0x2036336d, 0, "misc", "pd2/cartoicon_red_56"},  // m36
	{0x20366162, 1, "armor", "helmet/jawbone_cap"},  // ba6
	{0x20366170, 1, "armor", "shield/targe"},  // pa6
	{0x20366177, 1, "armor", "grimoires/oldbook"},  // wa6
	{0x2036626f, 1, "weapon", "orb/eagle_orb"},  // ob6
	{0x2036656e, 1, "armor", "voodoo_head/preserved_head"},  // ne6
	{0x20366d61, 1, "weapon", "bow/stag_bow"},  // am6
	{0x20366d75, 0, "misc", "body_part/fragment_poison"},  // um6
	{0x20367264, 1, "armor", "pelt/wolf_head"},  // dr6
	{0x2037306d, 0, "misc", "pd2/cartoicon_red_46"},  // m07
	{0x20373072, 0, "misc", "rune/tal_rune"},  // r07
	{0x2037316d, 0, "misc", "pd2/cartoicon_gold_29"},  // m17
	{0x20373172, 0, "misc", "rune/lum_rune"},  // r17
	{0x2037326d, 0, "misc", "pd2/cartoicon_red_49"},  // m27
	{0x20373272, 0, "misc", "rune/ohm_rune"},  // r27
	{0x2037336d, 0, "misc", "pd2/cartoicon_red_57"},  // m37
	{0x20376162, 1, "armor", "helmet/fanged_helm"},  // ba7
	{0x20376170, 1, "armor", "shield/rondache"},  // pa7
	{0x20376177, 1, "armor", "grimoires/tome_book"},  // wa7
	{0x20376237, 2, "weapon", "sword/bastard_sword"},  // 7b7
	{0x20376239, 1, "weapon", "polearm/bardiche"},  // 9b7
	{0x2037626f, 1, "weapon", "orb/sacred_globe"},  // ob7
	{0x2037656e, 1, "armor", "voodoo_head/zombie_head"},  // ne7
	{0x20376837, 2, "weapon", "polearm/halberd"},  // 7h7
	{0x20376c36, 2, "weapon", "bow/long_battle_bow"},  // 6l7
	{0x20376d37, 2, "weapon", "hammer/maul"},  // 7m7
	{0x20376d61, 1, "weapon", "bow/reflex_bow"},  // am7
	{0x20376f37, 2, "weapon", "polearm/bardiche"},  // 7o7
	{0x20377037, 2, "weapon", "spear/pike"},  // 7p7
	{0x20377264, 1, "armor", "pelt/hawk_helm"},  // dr7
	{0x20377336, 2, "weapon", "bow/short_battle_bow"},  // 6s7
	{0x20377337, 2, "weapon", "javelin/short_spear"},  // 7s7
	{0x2038306d, 0, "misc", "pd2/cartoicon_gold_22"},  // m08
	{0x20383072, 0, "misc", "rune/ral_rune"},  // r08
	{0x2038316d, 0, "misc", "pd2/cartoicon_red_43"},  // m18
	{0x20383172, 0, "misc", "rune/ko_rune"},  // r18
	{0x2038326d, 0, "misc", "pd2/cartoicon_gold_30"},  // m28
	{0x20383272, 0, "misc", "rune/lo_rune"},  // r28
	{0x2038336d, 0, "misc", "pd2/cartoicon_red_58"},  // m38
	{0x20386162, 1, "armor", "helmet/horned_helm"},  // ba8
	{0x20386170, 1, "armor", "shield/heraldic_shield"},  // pa8
	{0x20386177, 1, "armor", "grimoires/codex"},  // wa8
	{0x20386237, 2, "weapon", "axe/balanced_axe"},  // 7b8
	{0x20386239, 1, "weapon", "axe/balanced_axe"},  // 9b8
	{0x2038626f, 1, "weapon", "orb/smoked_sphere"},  // ob8
	{0x2038656e, 1, "armor", "voodoo_head/unraveller_head"},  // ne8
	{0x20386c38, 1, "weapon", "bow/long_battle_bow"},  // 8l8
	{0x20386d61, 1, "weapon", "spear/maiden_spear"},  // am8
	{0x20387264, 1, "armor", "pelt/antlers"},  // dr8
	{0x20387337, 2, "weapon", "polearm/scythe"},  // 7s8
	{0x20387338, 1, "weapon", "bow/short_battle_bow"},  // 8s8
	{0x20387339, 1, "weapon", "polearm/scythe"},  // 9s8
	{0x2039306d, 0, "misc", "pd2/cartoicon_red_41"},  // m09
	{0x20393072, 0, "misc", "rune/ort_rune"},  // r09
	{0x2039316d, 0, "misc", "pd2/cartoicon_red_44"},  // m19
	{0x20393172, 0, "misc", "rune/fal_rune"},  // r19
	{0x2039326d, 0, "misc", "pd2/cartoicon_gold_31"},  // m29
	{0x20393272, 0, "misc", "rune/sur_rune"},  // r29
	{0x2039336d, 0, "misc", "pd2/cartoicon_red_59"},  // m39
	{0x20396162, 1, "armor", "helmet/assault_helmet"},  // ba9
	{0x20396170, 1, "armor", "shield/aerin_shield"},  // pa9
	{0x20396177, 1, "armor", "grimoires/compendium"},  // wa9
	{0x20396239, 1, "weapon", "sword/bastard_sword"},  // 9b9
	{0x2039626f, 1, "weapon", "orb/clasped_orb"},  // ob9
	{0x2039656e, 1, "armor", "voodoo_head/gargoyle_head"},  // ne9
	{0x20396839, 1, "weapon", "polearm/halberd"},  // 9h9
	{0x20396875, 2, "armor", "helmet/bone_helm"},  // uh9
	{0x20396878, 1, "armor", "helmet/bone_helm"},  // xh9
	{0x20396d39, 1, "weapon", "hammer/maul"},  // 9m9
	{0x20396d61, 1, "weapon", "spear/maiden_pike"},  // am9
	{0x20397039, 1, "weapon", "spear/pike"},  // 9p9
	{0x20397264, 1, "armor", "pelt/falcon_mask"},  // dr9
	{0x20397339, 1, "weapon", "javelin/short_spear"},  // 9s9
	{0x20613237, 2, "weapon", "axe/double_axe"},  // 72a
	{0x20613239, 1, "weapon", "axe/double_axe"},  // 92a
	{0x20616162, 1, "armor", "helmet/avenger_guard"},  // baa
	{0x20616170, 1, "armor", "shield/crown_shield"},  // paa
	{0x20616177, 1, "armor", "grimoires/grimoire"},  // waa
	{0x20616237, 2, "weapon", "axe/broad_axe"},  // 7ba
	{0x20616239, 1, "weapon", "axe/broad_axe"},  // 9ba
	{0x2061626f, 1, "weapon", "orb/dragon_stone"},  // oba
	{0x20616275, 0, "misc", "key/skeleton_key"},  // uba
	{0x2061656c, 0, "armor", "armor/leather_armor"},  // lea
	{0x2061656e, 1, "armor", "voodoo_head/demon_head"},  // nea
	{0x20616575, 2, "armor", "armor/leather_armor"},  // uea
	{0x20616578, 1, "armor", "armor/leather_armor"},  // xea
	{0x20616737, 2, "weapon", "axe/great_axe"},  // 7ga
	{0x20616739, 1, "weapon", "axe/great_axe"},  // 9ga
	{0x20616837, 2, "weapon", "axe/hand_axe"},  // 7ha
	{0x20616839, 1, "weapon", "axe/hand_axe"},  // 9ha
	{0x20616a37, 2, "weapon", "javelin/javelin"},  // 7ja
	{0x20616a39, 1, "weapon", "javelin/javelin"},  // 9ja
	{0x20616c37, 2, "weapon", "axe/large_axe"},  // 7la
	{0x20616c39, 1, "weapon", "axe/large_axe"},  // 9la
	{0x20616c66, 0, "weapon", "mace/flail"},  // fla
	{0x20616c68, 0, "armor", "armor/hard_leather_armor"},  // hla
	{0x20616c75, 2, "armor", "armor/hard_leather_armor"},  // ula
	{0x20616c78, 1, "armor", "armor/hard_leather_armor"},  // xla
	{0x20616d37, 2, "weapon", "mace/mace"},  // 7ma
	{0x20616d39, 1, "weapon", "mace/mace"},  // 9ma
	{0x20616d61, 1, "weapon", "javelin/maiden_javelin"},  // ama
	{0x20616d67, 0, "weapon", "hammer/great_maul"},  // gma
	{0x20616f74, 0, "misc", "quest/token_of_absolution"},  // toa
	{0x20617037, 2, "weapon", "polearm/poleaxe"},  // 7pa
	{0x20617039, 1, "weapon", "polearm/poleaxe"},  // 9pa
	{0x20617264, 1, "armor", "pelt/spirit_mask"},  // dra
	{0x20617437, 2, "weapon", "axe/throwing_axe"},  // 7ta
	{0x20617439, 1, "weapon", "axe/throwing_axe"},  // 9ta
	{0x20617737, 2, "weapon", "axe/war_axe"},  // 7wa
	{0x20617739, 1, "weapon", "axe/war_axe"},  // 9wa
	{0x20626162, 2, "armor", "helmet/jawbone_cap"},  // bab
	{0x20626170, 2, "armor", "shield/targe"},  // pab
	{0x20626177, 2, "armor", "grimoires/oldbook"},  // wab
	{0x20626262, 0, "misc", "quest/lam_esens_tome"},  // bbb
	{0x2062626c, 0, "weapon", "bow/long_battle_bow"},  // lbb
	{0x2062626f, 2, "weapon", "orb/eagle_orb"},  // obb
	{0x20626273, 0, "weapon", "bow/short_battle_bow"},  // sbb
	{0x20626336, 2, "weapon", "bow/composite_bow"},  // 6cb
	{0x20626338, 1, "weapon", "bow/composite_bow"},  // 8cb
	{0x20626367, 0, "misc", "gem/chipped_saphire"},  // gcb
	{0x2062656e, 2, "armor", "voodoo_head/preserved_head"},  // neb
	{0x20626637, 2, "weapon", "sword/flamberge"},  // 7fb
	{0x20626639, 1, "weapon", "sword/flamberge"},  // 9fb
	{0x20626667, 0, "misc", "gem/flawed_saphire"},  // gfb
	{0x20626836, 2, "weapon", "bow/hunters_bow"},  // 6hb
	{0x20626838, 1, "weapon", "bow/hunters_bow"},  // 8hb
	{0x20626875, 2, "armor", "boot/plate_boots"},  // uhb
	{0x20626878, 1, "armor", "boot/plate_boots"},  // xhb
	{0x2062687a, 1, "armor", "belt/girdle_h"},  // zhb
	{0x20626c36, 2, "weapon", "bow/long_bow"},  // 6lb
	{0x20626c38, 1, "weapon", "bow/long_bow"},  // 8lb
	{0x20626c63, 0, "weapon", "club/club"},  // clb
	{0x20626c66, 0, "weapon", "sword/flamberge"},  // flb
	{0x20626c67, 0, "misc", "gem/flawless_saphire"},  // glb
	{0x20626c75, 2, "armor", "boot/leather_boots"},  // ulb
	{0x20626c78, 1, "armor", "boot/leather_boots"},  // xlb
	{0x20626c7a, 1, "armor", "belt/sash_l"},  // zlb
	{0x20626d61, 2, "weapon", "bow/stag_bow"},  // amb
	{0x20626d75, 2, "armor", "boot/chain_boots"},  // umb
	{0x20626d78, 1, "armor", "boot/chain_boots"},  // xmb
	{0x20626d7a, 1, "armor", "belt/belt_m"},  // zmb
	{0x20627067, 0, "misc", "gem/perfect_saphire"},  // gpb
	{0x20627264, 2, "armor", "pelt/wolf_head"},  // drb
	{0x20627268, 0, "misc", "herb/herb"},  // hrb
	{0x20627277, 0, "weapon", "h2h/katar"},  // wrb
	{0x20627336, 2, "weapon", "bow/short_bow"},  // 6sb
	{0x20627337, 2, "weapon", "sword/saber"},  // 7sb
	{0x20627338, 1, "weapon", "bow/short_bow"},  // 8sb
	{0x20627339, 1, "weapon", "sword/saber"},  // 9sb
	{0x20627367, 0, "misc", "gem/saphire"},  // gsb
	{0x20627475, 2, "armor", "boot/light_plate_boots"},  // utb
	{0x20627478, 1, "armor", "boot/light_plate_boots"},  // xtb
	{0x2062747a, 1, "armor", "belt/heavy_belt"},  // ztb
	{0x20627675, 2, "armor", "boot/heavy_boots"},  // uvb
	{0x20627678, 1, "armor", "boot/heavy_boots"},  // xvb
	{0x2062767a, 1, "armor", "belt/light_belt"},  // zvb
	{0x20627737, 2, "weapon", "h2h/katar"},  // 7wb
	{0x20627739, 1, "weapon", "h2h/katar"},  // 9wb
	{0x2062776c, 0, "weapon", "bow/long_war_bow"},  // lwb
	{0x20627773, 0, "weapon", "bow/short_war_bow"},  // swb
	{0x20627868, 0, "weapon", "bow/heavy_crossbow"},  // hxb
	{0x2062786c, 0, "weapon", "bow/light_crossbow"},  // lxb
	{0x2062786d, 0, "weapon", "bow/crossbow"},  // mxb
	{0x20627872, 0, "weapon", "bow/repeating_crossbow"},  // rxb
	{0x20636162, 2, "armor", "helmet/fanged_helm"},  // bac
	{0x2063616d, 0, "weapon", "mace/mace"},  // mac
	{0x20636170, 2, "armor", "shield/rondache"},  // pac
	{0x20636177, 2, "armor", "grimoires/tome_book"},  // wac
	{0x2063626f, 2, "weapon", "orb/sacred_globe"},  // obc
	{0x20636637, 2, "weapon", "sword/falchion"},  // 7fc
	{0x20636639, 1, "weapon", "sword/falchion"},  // 9fc
	{0x20636875, 2, "armor", "belt/girdle_h"},  // uhc
	{0x20636b73, 0, "misc", "gem/chipped_skull"},  // skc
	{0x20636c66, 0, "weapon", "sword/falchion"},  // flc
	{0x20636c75, 2, "armor", "belt/sash_l"},  // ulc
	{0x20636d61, 2, "weapon", "bow/reflex_bow"},  // amc
	{0x20636d75, 2, "armor", "belt/belt_m"},  // umc
	{0x20637073, 0, "weapon", "club/spiked_club"},  // spc
	{0x20637264, 2, "armor", "pelt/hawk_helm"},  // drc
	{0x20637330, 0, "misc", "scroll/identify_scroll"},  // 0sc
	{0x20637337, 2, "weapon", "scepter/scepter"},  // 7sc
	{0x20637339, 1, "weapon", "scepter/scepter"},  // 9sc
	{0x20637367, 0, "weapon", "scepter/grand_scepter"},  // gsc
	{0x20637369, 0, "misc", "scroll/identify_scroll"},  // isc
	{0x20637374, 0, "misc", "scroll/town_portal_scroll"},  // tsc
	{0x20637377, 0, "weapon", "polearm/war_scythe"},  // wsc
	{0x20637475, 2, "armor", "belt/heavy_belt"},  // utc
	{0x20637562, 0, "armor", "shield/buckler"},  // buc
	{0x20637575, 2, "armor", "shield/buckler"},  // uuc
	{0x20637578, 1, "armor", "shield/buckler"},  // xuc
	{0x20637675, 2, "armor", "belt/light_belt"},  // uvc
	{0x20637737, 2, "weapon", "polearm/war_scythe"},  // 7wc
	{0x20637739, 1, "weapon", "polearm/war_scythe"},  // 9wc
	{0x20646162, 2, "armor", "helmet/horned_helm"},  // bad
	{0x20646170, 2, "armor", "shield/heraldic_shield"},  // pad
	{0x20646177, 2, "armor", "grimoires/codex"},  // wad
	{0x2064626f, 2, "weapon", "orb/smoked_sphere"},  // obd
	{0x20646566, 0, "misc", "quest/festering_essence_of_destruction"},  // fed
	{0x2064656e, 2, "armor", "voodoo_head/unraveller_head"},  // ned
	{0x20646737, 2, "weapon", "sword/great_sword"},  // 7gd
	{0x20646739, 1, "weapon", "sword/great_sword"},  // 9gd
	{0x20646972, 0, "misc", "pd2/invrathmaidbk"},  // rid
	{0x20646b62, 0, "misc", "scroll/deciphered_bark_scroll"},  // bkd
	{0x20646c62, 0, "weapon", "knife/blade"},  // bld
	{0x20646c66, 0, "armor", "armor/field_plate"},  // fld
	{0x20646c67, 0, "misc", "gold/gold"},  // gld
	{0x20646c75, 2, "armor", "armor/field_plate"},  // uld
	{0x20646c78, 1, "armor", "armor/field_plate"},  // xld
	{0x20646d61, 2, "weapon", "spear/maiden_spear"},  // amd
	{0x20646e77, 0, "weapon", "wand/wand"},  // wnd
	{0x20647264, 2, "armor", "pelt/antlers"},  // drd
	{0x20647362, 0, "weapon", "sword/broad_sword"},  // bsd
	{0x20647367, 0, "weapon", "sword/great_sword"},  // gsd
	{0x2064736c, 0, "weapon", "sword/long_sword"},  // lsd
	{0x20647373, 0, "weapon", "sword/short_sword"},  // ssd
	{0x20647377, 0, "weapon", "sword/war_sword"},  // wsd
	{0x20647473, 0, "misc", "body_part/flag"},  // std
	{0x20647737, 2, "weapon", "sword/war_sword"},  // 7wd
	{0x20647739, 1, "weapon", "sword/war_sword"},  // 9wd
	{0x20656162, 2, "armor", "helmet/assault_helmet"},  // bae
	{0x20656170, 2, "armor", "shield/aerin_shield"},  // pae
	{0x20656177, 2, "armor", "grimoires/compendium"},  // wae
	{0x2065626f, 2, "weapon", "orb/clasped_orb"},  // obe
	{0x20656272, 2, "armor", "belt/heavy_belt"},  // rbe
	{0x20656369, 0, "misc", "quest/scroll_of_self_resurrect"},  // ice
	{0x2065656e, 2, "armor", "voodoo_head/gargoyle_head"},  // nee
	{0x20656d61, 2, "weapon", "spear/maiden_pike"},  // ame
	{0x20657073, 0, "misc", "body_part/soul"},  // spe
	{0x20657264, 2, "armor", "pelt/falcon_mask"},  // dre
	{0x20657861, 0, "weapon", "axe/axe"},  // axe
	{0x20666162, 2, "armor", "helmet/avenger_guard"},  // baf
	{0x20666170, 2, "armor", "shield/crown_shield"},  // paf
	{0x20666177, 2, "armor", "grimoires/grimoire"},  // waf
	{0x2066626f, 2, "weapon", "orb/dragon_stone"},  // obf
	{0x2066656e, 2, "armor", "voodoo_head/demon_head"},  // nef
	{0x20666b62, 0, "weapon", "knife/balanced_knife"},  // bkf
	{0x20666b73, 0, "misc", "gem/flawed_skull"},  // skf
	{0x20666b74, 0, "weapon", "knife/throwing_knife"},  // tkf
	{0x20666d61, 2, "weapon", "javelin/maiden_javelin"},  // amf
	{0x20667068, 0, "misc", "potion/full_healing_potion"},  // hpf
	{0x2066706d, 0, "misc", "potion/full_mana_potion"},  // mpf
	{0x20667264, 2, "armor", "pelt/spirit_mask"},  // drf
	{0x2066736d, 0, "weapon", "staff/staff_of_the_kings"},  // msf
	{0x20667837, 2, "weapon", "h2h/hatchet_hands"},  // 7xf
	{0x20667839, 1, "weapon", "h2h/hatchet_hands"},  // 9xf
	{0x20667861, 0, "weapon", "h2h/hatchet_hands"},  // axf
	{0x20676367, 0, "misc", "gem/chipped_emerald"},  // gcg
	{0x20676437, 2, "weapon", "knife/dagger"},  // 7dg
	{0x20676439, 1, "weapon", "knife/dagger"},  // 9dg
	{0x2067656c, 0, "weapon", "club/wirts_leg"},  // leg
	{0x2067656e, 2, "armor", "voodoo_head/zombie_head"},  // neg
	{0x20676667, 0, "misc", "gem/flawed_emerald"},  // gfg
	{0x20676875, 2, "armor", "glove/gaunlets_h"},  // uhg
	{0x20676878, 1, "armor", "glove/gaunlets_h"},  // xhg
	{0x20676c66, 0, "misc", "body_part/flag"},  // flg
	{0x20676c67, 0, "misc", "gem/flawless_emerald"},  // glg
	{0x20676c75, 2, "armor", "glove/gloves_l"},  // ulg
	{0x20676c78, 1, "armor", "glove/gloves_l"},  // xlg
	{0x20676d75, 2, "armor", "glove/bracers_m"},  // umg
	{0x20676d78, 1, "armor", "glove/bracers_m"},  // xmg
	{0x20676e66, 0, "misc", "body_part/fang"},  // fng
	{0x20676e72, 0, "armor", "armor/ring_mail"},  // rng
	{0x20676e75, 2, "armor", "armor/ring_mail"},  // ung
	{0x20676e78, 1, "armor", "armor/ring_mail"},  // xng
	{0x20677067, 0, "misc", "gem/perfect_emerald"},  // gpg
	{0x2067726c, 0, "armor", "shield/large_shield"},  // lrg
	{0x20677275, 2, "armor", "shield/large_shield"},  // urg
	{0x20677278, 1, "armor", "shield/large_shield"},  // xrg
	{0x20677367, 0, "misc", "gem/emerald"},  // gsg
	{0x20677475, 2, "armor", "glove/light_gauntlets"},  // utg
	{0x20677478, 1, "armor", "glove/light_gauntlets"},  // xtg
	{0x20677675, 2, "armor", "glove/heavy_gloves"},  // uvg
	{0x20677678, 1, "armor", "glove/heavy_gloves"},  // xvg
	{0x20683237, 2, "weapon", "sword/two_handed_sword"},  // 72h
	{0x20683239, 1, "weapon", "sword/two_handed_sword"},  // 92h
	{0x20686374, 0, "misc", "torch/torch"},  // tch
	{0x20686563, 0, "misc", "quest/charged_essense_of_hatred"},  // ceh
	{0x20686668, 0, "weapon", "hammer/hellforge_hammer"},  // hfh
	{0x20687362, 0, "armor", "shield/bone_shield"},  // bsh
	{0x20687375, 2, "armor", "shield/bone_shield"},  // ush
	{0x20687378, 1, "armor", "shield/bone_shield"},  // xsh
	{0x20687467, 0, "armor", "armor/gothic_plate"},  // gth
	{0x20687475, 2, "armor", "armor/gothic_plate"},  // uth
	{0x20687478, 1, "armor", "armor/gothic_plate"},  // xth
	{0x20687737, 2, "weapon", "hammer/war_hammer"},  // 7wh
	{0x20687739, 1, "weapon", "hammer/war_hammer"},  // 9wh
	{0x20696437, 2, "weapon", "knife/dirk"},  // 7di
	{0x20696439, 1, "weapon", "knife/dirk"},  // 9di
	{0x20696737, 2, "weapon", "axe/giant_axe"},  // 7gi
	{0x20696739, 1, "weapon", "axe/giant_axe"},  // 9gi
	{0x20697037, 2, "weapon", "javelin/pilum"},  // 7pi
	{0x20697039, 1, "weapon", "javelin/pilum"},  // 9pi
	{0x2069706d, 0, "weapon", "axe/military_pick"},  // mpi
	{0x2069726b, 0, "weapon", "knife/kriss"},  // kri
	{0x20697274, 0, "weapon", "spear/trident"},  // tri
	{0x20697571, 0, "armor", "armor/quilted_armor"},  // qui
	{0x20697575, 2, "armor", "armor/quilted_armor"},  // uui
	{0x20697578, 1, "armor", "armor/quilted_armor"},  // xui
	{0x206b6237, 2, "weapon", "knife/balanced_knife"},  // 7bk
	{0x206b6239, 1, "weapon", "knife/balanced_knife"},  // 9bk
	{0x206b6269, 0, "misc", "book/identify_book"},  // ibk
	{0x206b6274, 0, "misc", "book/town_portal_book"},  // tbk
	{0x206b6970, 0, "weapon", "spear/pike"},  // pik
	{0x206b7073, 0, "armor", "shield/spiked_shield"},  // spk
	{0x206b7075, 2, "armor", "shield/spiked_shield"},  // upk
	{0x206b7078, 1, "armor", "shield/spiked_shield"},  // xpk
	{0x206b736d, 0, "armor", "helmet/mask"},  // msk
	{0x206b7375, 2, "armor", "helmet/mask"},  // usk
	{0x206b7378, 1, "armor", "helmet/mask"},  // xsk
	{0x206b7437, 2, "weapon", "knife/throwing_knife"},  // 7tk
	{0x206b7439, 1, "weapon", "knife/throwing_knife"},  // 9tk
	{0x206c6162, 0, "weapon", "axe/balanced_axe"},  // bal
	{0x206c6168, 0, "weapon", "polearm/halberd"},  // hal
	{0x206c6174, 0, "misc", "body_part/tail"},  // tal
	{0x206c6237, 2, "weapon", "knife/blade"},  // 7bl
	{0x206c6239, 1, "weapon", "knife/blade"},  // 9bl
	{0x206c6268, 0, "armor", "belt/girdle_h"},  // hbl
	{0x206c626c, 0, "armor", "belt/sash_l"},  // lbl
	{0x206c626d, 0, "armor", "belt/belt_m"},  // mbl
	{0x206c6274, 0, "armor", "belt/heavy_belt"},  // tbl
	{0x206c6276, 0, "armor", "belt/light_belt"},  // vbl
	{0x206c6337, 2, "weapon", "club/club"},  // 7cl
	{0x206c6339, 1, "weapon", "club/club"},  // 9cl
	{0x206c6373, 0, "armor", "armor/scale_mail"},  // scl
	{0x206c6375, 2, "armor", "armor/scale_mail"},  // ucl
	{0x206c6378, 1, "armor", "armor/scale_mail"},  // xcl
	{0x206c6637, 2, "weapon", "mace/flail"},  // 7fl
	{0x206c6639, 1, "weapon", "mace/flail"},  // 9fl
	{0x206c6737, 2, "weapon", "javelin/glaive"},  // 7gl
	{0x206c6739, 1, "weapon", "javelin/glaive"},  // 9gl
	{0x206c6768, 0, "armor", "glove/gaunlets_h"},  // hgl
	{0x206c676c, 0, "armor", "glove/gloves_l"},  // lgl
	{0x206c676d, 0, "armor", "glove/bracers_m"},  // mgl
	{0x206c6774, 0, "armor", "glove/light_gauntlets"},  // tgl
	{0x206c6776, 0, "armor", "glove/heavy_gloves"},  // vgl
	{0x206c6866, 0, "armor", "helmet/full_helm"},  // fhl
	{0x206c6875, 2, "armor", "helmet/full_helm"},  // uhl
	{0x206c6878, 1, "armor", "helmet/full_helm"},  // xhl
	{0x206c6970, 0, "weapon", "javelin/pilum"},  // pil
	{0x206c6b73, 0, "misc", "gem/flawless_skull"},  // skl
	{0x206c6c71, 0, "misc", "body_part/quill"},  // qll
	{0x206c6d73, 0, "armor", "shield/small_shield"},  // sml
	{0x206c6d75, 2, "armor", "shield/small_shield"},  // uml
	{0x206c6d78, 1, "armor", "shield/small_shield"},  // xml
	{0x206c6f73, 0, "misc", "body_part/soul"},  // sol
	{0x206c7062, 0, "misc", "potion/full_mana_potion"},  // bpl
	{0x206c7067, 0, "weapon", "potion/strangling_gas_potion"},  // gpl
	{0x206c706f, 0, "weapon", "potion/fulminating_potion"},  // opl
	{0x206c7072, 0, "misc", "potion/full_healing_potion"},  // rpl
	{0x206c7073, 0, "armor", "armor/splint_mail"},  // spl
	{0x206c7075, 2, "armor", "armor/splint_mail"},  // upl
	{0x206c7078, 1, "armor", "armor/splint_mail"},  // xpl
	{0x206c7462, 0, "weapon", "h2h/claws"},  // btl
	{0x206c7566, 0, "armor", "armor/full_plate_mail"},  // ful
	{0x206c7575, 2, "armor", "armor/full_plate_mail"},  // uul
	{0x206c7578, 1, "armor", "armor/full_plate_mail"},  // xul
	{0x206c7672, 0, "misc", "potion/full_rejuv_potion"},  // rvl
	{0x206d6172, 0, "misc", "amulet/amulet"},  // ram
	{0x206d6337, 2, "weapon", "sword/claymore"},  // 7cm
	{0x206d6339, 1, "weapon", "sword/claymore"},  // 9cm
	{0x206d6373, 0, "weapon", "sword/scimitar"},  // scm
	{0x206d6468, 0, "weapon", "hammer/horadric_malus"},  // hdm
	{0x206d6737, 2, "weapon", "hammer/great_maul"},  // 7gm
	{0x206d6739, 1, "weapon", "hammer/great_maul"},  // 9gm
	{0x206d6862, 0, "armor", "helmet/bone_helm"},  // bhm
	{0x206d6867, 0, "armor", "helmet/great_helm"},  // ghm
	{0x206d6875, 2, "armor", "helmet/great_helm"},  // uhm
	{0x206d6877, 0, "weapon", "hammer/war_hammer"},  // whm
	{0x206d6878, 1, "armor", "helmet/great_helm"},  // xhm
	{0x206d6c63, 0, "weapon", "sword/claymore"},  // clm
	{0x206d6c68, 0, "armor", "helmet/helm"},  // hlm
	{0x206d6c75, 2, "armor", "helmet/helm"},  // ulm
	{0x206d6c78, 1, "armor", "helmet/helm"},  // xlm
	{0x206d7067, 0, "weapon", "potion/choking_gas_potion"},  // gpm
	{0x206d706f, 0, "weapon", "potion/exploding_potion"},  // opm
	{0x206d7337, 2, "weapon", "sword/scimitar"},  // 7sm
	{0x206d7339, 1, "weapon", "sword/scimitar"},  // 9sm
	{0x206e6863, 0, "armor", "armor/chain_mail"},  // chn
	{0x206e6864, 0, "misc", "body_part/fang"},  // dhn
	{0x206e6875, 2, "armor", "armor/chain_mail"},  // uhn
	{0x206e6878, 1, "armor", "armor/chain_mail"},  // xhn
	{0x206e6972, 0, "misc", "ring/ring"},  // rin
	{0x206e7262, 0, "weapon", "spear/brandistock"},  // brn
	{0x206e7263, 0, "armor", "helmet/crown"},  // crn
	{0x206e7268, 0, "misc", "body_part/horn"},  // hrn
	{0x206e7275, 2, "armor", "helmet/crown"},  // urn
	{0x206e7278, 1, "armor", "helmet/crown"},  // xrn
	{0x206e7737, 2, "weapon", "wand/wand"},  // 7wn
	{0x206e7739, 1, "weapon", "wand/wand"},  // 9wn
	{0x206e7762, 0, "weapon", "wand/bone_wand"},  // bwn
	{0x206e7767, 0, "weapon", "wand/grim_wand"},  // gwn
	{0x206e7779, 0, "weapon", "wand/yew_wand"},  // ywn
	{0x206f7068, 0, "misc", "potion/healing_potion"},  // hpo
	{0x206f706d, 0, "misc", "potion/mana_potion"},  // mpo
	{0x206f7637, 2, "weapon", "polearm/voulge"},  // 7vo
	{0x206f7639, 1, "weapon", "polearm/voulge"},  // 9vo
	{0x20706163, 0, "armor", "helmet/cap_hat"},  // cap
	{0x20706175, 2, "armor", "helmet/cap_hat"},  // uap
	{0x20706178, 1, "armor", "helmet/cap_hat"},  // xap
	{0x20706373, 0, "weapon", "scepter/scepter"},  // scp
	{0x20706976, 0, "misc", "amulet/viper_amulet"},  // vip
	{0x20706b73, 0, "armor", "helmet/skull_cap"},  // skp
	{0x20706b75, 2, "armor", "helmet/skull_cap"},  // ukp
	{0x20706b78, 1, "armor", "helmet/skull_cap"},  // xkp
	{0x20706d37, 2, "weapon", "axe/military_pick"},  // 7mp
	{0x20706d39, 1, "weapon", "axe/military_pick"},  // 9mp
	{0x2070706c, 0, "misc", "pd2/invlpp"},  // lpp
	{0x20707337, 2, "weapon", "club/spiked_club"},  // 7sp
	{0x20707339, 1, "weapon", "club/spiked_club"},  // 9sp
	{0x20707373, 0, "weapon", "javelin/short_spear"},  // ssp
	{0x20707374, 0, "weapon", "javelin/throwing_spear"},  // tsp
	{0x20707377, 0, "weapon", "scepter/war_scepter"},  // wsp
	{0x2070746c, 0, "armor", "armor/light_plate"},  // ltp
	{0x20707472, 0, "misc", "pd2/invrathmatpbk"},  // rtp
	{0x20707475, 2, "armor", "armor/light_plate"},  // utp
	{0x20707478, 1, "armor", "armor/light_plate"},  // xtp
	{0x20726137, 2, "weapon", "h2h/katar"},  // 7ar
	{0x20726139, 1, "weapon", "h2h/katar"},  // 9ar
	{0x20726161, 0, "armor", "armor/ancient_armor"},  // aar
	{0x20726162, 0, "weapon", "polearm/bardiche"},  // bar
	{0x20726165, 0, "misc", "body_part/player_ear"},  // ear
	{0x20726172, 2, "armor", "armor/chain_mail"},  // rar
	{0x20726175, 2, "armor", "armor/ancient_armor"},  // uar
	{0x20726178, 1, "armor", "armor/ancient_armor"},  // xar
	{0x20726237, 2, "weapon", "spear/brandistock"},  // 7br
	{0x20726239, 1, "weapon", "spear/brandistock"},  // 9br
	{0x2072626d, 0, "misc", "body_part/brain"},  // mbr
	{0x20726271, 0, "misc", "body_part/brain"},  // qbr
	{0x20726273, 0, "weapon", "sword/saber"},  // sbr
	{0x20726337, 2, "weapon", "sword/crystal_sword"},  // 7cr
	{0x20726339, 1, "weapon", "sword/crystal_sword"},  // 9cr
	{0x20726367, 0, "misc", "gem/chipped_ruby"},  // gcr
	{0x20726667, 0, "misc", "gem/flawed_ruby"},  // gfr
	{0x20726764, 0, "weapon", "knife/dagger"},  // dgr
	{0x20726871, 0, "misc", "body_part/heart"},  // qhr
	{0x20726964, 0, "weapon", "knife/dirk"},  // dir
	{0x20726b37, 2, "weapon", "knife/kriss"},  // 7kr
	{0x20726b39, 1, "weapon", "knife/kriss"},  // 9kr
	{0x20726b73, 0, "weapon", "h2h/scissors_katar"},  // skr
	{0x20726c67, 0, "misc", "gem/flawless_ruby"},  // glr
	{0x20727067, 0, "misc", "gem/perfect_ruby"},  // gpr
	{0x20727073, 0, "weapon", "spear/spear"},  // spr
	{0x20727137, 2, "weapon", "h2h/scissors_katar"},  // 7qr
	{0x20727139, 1, "weapon", "h2h/scissors_katar"},  // 9qr
	{0x20727337, 2, "weapon", "spear/spear"},  // 7sr
	{0x20727339, 1, "weapon", "spear/spear"},  // 9sr
	{0x20727367, 0, "misc", "gem/ruby"},  // gsr
	{0x20727437, 2, "weapon", "spear/trident"},  // 7tr
	{0x20727439, 1, "weapon", "spear/trident"},  // 9tr
	{0x2072746b, 0, "weapon", "h2h/katar"},  // ktr
	{0x20736236, 2, "weapon", "staff/battle_staff"},  // 6bs
	{0x20736237, 2, "weapon", "sword/broad_sword"},  // 7bs
	{0x20736238, 1, "weapon", "staff/battle_staff"},  // 8bs
	{0x20736239, 1, "weapon", "sword/broad_sword"},  // 9bs
	{0x20736336, 2, "weapon", "staff/gnarled_staff"},  // 6cs
	{0x20736337, 2, "weapon", "h2h/hatchet_hands"},  // 7cs
	{0x20736338, 1, "weapon", "staff/gnarled_staff"},  // 8cs
	{0x20736339, 1, "weapon", "h2h/hatchet_hands"},  // 9cs
	{0x20736563, 0, "weapon", "h2h/hatchet_hands"},  // ces
	{0x20736574, 0, "misc", "quest/twisted_essence_of_suffering"},  // tes
	{0x20736737, 2, "weapon", "sword/giant_sword"},  // 7gs
	{0x20736739, 1, "weapon", "sword/giant_sword"},  // 9gs
	{0x20736832, 0, "weapon", "sword/two_handed_sword"},  // 2hs
	{0x20736967, 0, "weapon", "sword/giant_sword"},  // gis
	{0x20736b62, 0, "misc", "quest/bark_scroll"},  // bks
	{0x20736c36, 2, "weapon", "staff/long_staff"},  // 6ls
	{0x20736c37, 2, "weapon", "sword/long_sword"},  // 7ls
	{0x20736c38, 1, "weapon", "staff/long_staff"},  // 8ls
	{0x20736c39, 1, "weapon", "sword/long_sword"},  // 9ls
	{0x20736d77, 0, "misc", "potion/thawing_potion"},  // wms
	{0x20737062, 0, "misc", "potion/mana_potion"},  // bps
	{0x20737067, 0, "weapon", "potion/rancid_gas_potion"},  // gps
	{0x2073706f, 0, "weapon", "potion/oil_potion"},  // ops
	{0x20737072, 0, "misc", "potion/healing_potion"},  // rps
	{0x20737076, 0, "misc", "potion/stamina_potion"},  // vps
	{0x20737079, 0, "misc", "potion/antidote_potion"},  // yps
	{0x20737137, 2, "weapon", "scepter/grand_scepter"},  // 7qs
	{0x20737139, 1, "weapon", "scepter/grand_scepter"},  // 9qs
	{0x20737262, 0, "armor", "armor/breast_plate"},  // brs
	{0x20737263, 0, "weapon", "sword/crystal_sword"},  // crs
	{0x20737275, 2, "armor", "armor/breast_plate"},  // urs
	{0x20737278, 1, "armor", "armor/breast_plate"},  // xrs
	{0x20737336, 2, "weapon", "staff/short_staff"},  // 6ss
	{0x20737337, 2, "weapon", "sword/short_sword"},  // 7ss
	{0x20737338, 1, "weapon", "staff/short_staff"},  // 8ss
	{0x20737339, 1, "weapon", "sword/short_sword"},  // 9ss
	{0x20737361, 0, "misc", "quest/book_of_skill"},  // ass
	{0x2073736d, 0, "misc", "quest/mephisto_soul_stone"},  // mss
	{0x20737377, 0, "misc", "pd2/invwss"},  // wss
	{0x20737437, 2, "weapon", "javelin/throwing_spear"},  // 7ts
	{0x20737439, 1, "weapon", "javelin/throwing_spear"},  // 9ts
	{0x20737467, 0, "armor", "shield/gothic_shield"},  // gts
	{0x20737475, 2, "armor", "shield/gothic_shield"},  // uts
	{0x20737478, 1, "armor", "shield/gothic_shield"},  // xts
	{0x20737672, 0, "misc", "potion/rejuv_potion"},  // rvs
	{0x20737736, 2, "weapon", "staff/war_staff"},  // 6ws
	{0x20737737, 2, "weapon", "scepter/war_scepter"},  // 7ws
	{0x20737738, 1, "weapon", "staff/war_staff"},  // 8ws
	{0x20737739, 1, "weapon", "scepter/war_scepter"},  // 9ws
	{0x20746237, 2, "weapon", "axe/battle_axe"},  // 7bt
	{0x20746239, 1, "weapon", "axe/battle_axe"},  // 9bt
	{0x20746268, 0, "armor", "boot/plate_boots"},  // hbt
	{0x2074626c, 0, "armor", "boot/leather_boots"},  // lbt
	{0x2074626d, 0, "armor", "boot/chain_boots"},  // mbt
	{0x20746274, 0, "armor", "boot/light_plate_boots"},  // tbt
	{0x20746276, 0, "armor", "boot/heavy_boots"},  // vbt
	{0x20746562, 0, "misc", "quest/burning_essence_of_terror"},  // bet
	{0x2074696b, 0, "armor", "shield/kite_shield"},  // kit
	{0x20746975, 2, "armor", "shield/kite_shield"},  // uit
	{0x20746978, 1, "armor", "shield/kite_shield"},  // xit
	{0x20746c70, 0, "armor", "armor/plate_mail"},  // plt
	{0x20746c75, 2, "armor", "armor/plate_mail"},  // ult
	{0x20746c78, 1, "armor", "armor/plate_mail"},  // xlt
	{0x20746d37, 2, "weapon", "mace/morning_star"},  // 7mt
	{0x20746d39, 1, "weapon", "mace/morning_star"},  // 9mt
	{0x20747073, 0, "weapon", "spear/spetum"},  // spt
	{0x20747268, 0, "misc", "body_part/heart"},  // hrt
	{0x20747337, 2, "weapon", "spear/spetum"},  // 7st
	{0x20747339, 1, "weapon", "spear/spetum"},  // 9st
	{0x20747362, 0, "weapon", "staff/battle_staff"},  // bst
	{0x20747363, 0, "weapon", "staff/gnarled_staff"},  // cst
	{0x20747368, 0, "weapon", "staff/horadric_staff"},  // hst
	{0x2074736c, 0, "weapon", "staff/long_staff"},  // lst
	{0x2074736d, 0, "weapon", "mace/morning_star"},  // mst
	{0x20747373, 0, "weapon", "staff/short_staff"},  // sst
	{0x20747377, 0, "weapon", "staff/war_staff"},  // wst
	{0x2075616d, 0, "weapon", "hammer/maul"},  // mau
	{0x20756b73, 0, "misc", "gem/skull"},  // sku
	{0x20756d61, 0, "misc", "amulet/amulet"},  // amu
	{0x20756f76, 0, "weapon", "polearm/voulge"},  // vou
	{0x20757473, 0, "armor", "armor/studded_leather"},  // stu
	{0x20757475, 2, "armor", "armor/studded_leather"},  // utu
	{0x20757478, 1, "armor", "armor/studded_leather"},  // xtu
	{0x2076616a, 0, "weapon", "javelin/javelin"},  // jav
	{0x20766367, 0, "misc", "gem/chipped_amethyst"},  // gcv
	{0x20766667, 0, "misc", "gem/flawed_amethyst"},  // gfv
	{0x20766c67, 0, "weapon", "javelin/glaive"},  // glv
	{0x20767067, 0, "misc", "gem/perfect_amethyst"},  // gpv
	{0x20767161, 0, "misc", "quiver/arrows"},  // aqv
	{0x20767163, 0, "misc", "quiver/bolts"},  // cqv
	{0x20767367, 0, "misc", "gem/amethyst"},  // gsv
	{0x2076756c, 0, "misc", "key/mephisto_key"},  // luv
	{0x20767a67, 0, "misc", "gem/flawless_amethyst"},  // gzv
	{0x2077616a, 0, "misc", "body_part/jawbone"},  // jaw
	{0x20776237, 2, "weapon", "wand/bone_wand"},  // 7bw
	{0x20776239, 1, "weapon", "wand/bone_wand"},  // 9bw
	{0x20776263, 0, "weapon", "bow/composite_bow"},  // cbw
	{0x20776268, 0, "weapon", "bow/hunters_bow"},  // hbw
	{0x2077626c, 0, "weapon", "bow/long_bow"},  // lbw
	{0x20776273, 0, "weapon", "bow/short_bow"},  // sbw
	{0x20776367, 0, "misc", "gem/chipped_diamond"},  // gcw
	{0x2077656a, 0, "misc", "gem/perfect_diamond"},  // jew
	{0x20776667, 0, "misc", "gem/flawed_diamond"},  // gfw
	{0x20776737, 2, "weapon", "wand/grim_wand"},  // 7gw
	{0x20776739, 1, "weapon", "wand/grim_wand"},  // 9gw
	{0x20776a63, 0, "misc", "gem/perfect_diamond"},  // cjw
	{0x20776c36, 2, "weapon", "bow/long_war_bow"},  // 6lw
	{0x20776c37, 2, "weapon", "h2h/claws"},  // 7lw
	{0x20776c38, 1, "weapon", "bow/long_war_bow"},  // 8lw
	{0x20776c39, 1, "weapon", "h2h/claws"},  // 9lw
	{0x20776c63, 0, "weapon", "h2h/claws"},  // clw
	{0x20776c67, 0, "misc", "gem/flawless_diamond"},  // glw
	{0x20776f74, 0, "armor", "shield/tower_shield"},  // tow
	{0x20776f75, 2, "armor", "shield/tower_shield"},  // uow
	{0x20776f78, 1, "armor", "shield/tower_shield"},  // xow
	{0x20777067, 0, "misc", "gem/perfect_diamond"},  // gpw
	{0x20777336, 2, "weapon", "bow/short_war_bow"},  // 6sw
	{0x20777338, 1, "weapon", "bow/short_war_bow"},  // 8sw
	{0x20777362, 0, "weapon", "sword/bastard_sword"},  // bsw
	{0x20777367, 0, "misc", "gem/diamond"},  // gsw
	{0x20777437, 2, "weapon", "h2h/claws"},  // 7tw
	{0x20777439, 1, "weapon", "h2h/claws"},  // 9tw
	{0x20777937, 2, "weapon", "wand/yew_wand"},  // 7yw
	{0x20777939, 1, "weapon", "wand/yew_wand"},  // 9yw
	{0x20786132, 0, "weapon", "axe/double_axe"},  // 2ax
	{0x20786137, 2, "weapon", "axe/axe"},  // 7ax
	{0x20786139, 1, "weapon", "axe/axe"},  // 9ax
	{0x20786162, 0, "weapon", "axe/broad_axe"},  // bax
	{0x20786167, 0, "weapon", "axe/great_axe"},  // gax
	{0x20786168, 0, "weapon", "axe/hand_axe"},  // hax
	{0x2078616c, 0, "weapon", "axe/large_axe"},  // lax
	{0x20786170, 0, "weapon", "polearm/poleaxe"},  // pax
	{0x20786174, 0, "weapon", "axe/throwing_axe"},  // tax
	{0x20786177, 0, "weapon", "axe/war_axe"},  // wax
	{0x20786836, 2, "weapon", "bow/heavy_crossbow"},  // 6hx
	{0x20786838, 1, "weapon", "bow/heavy_crossbow"},  // 8hx
	{0x20786967, 0, "weapon", "axe/giant_axe"},  // gix
	{0x20786c36, 2, "weapon", "bow/light_crossbow"},  // 6lx
	{0x20786c38, 1, "weapon", "bow/light_crossbow"},  // 8lx
	{0x20786c65, 0, "misc", "potion/elixir"},  // elx
	{0x20786d36, 2, "weapon", "bow/crossbow"},  // 6mx
	{0x20786d38, 1, "weapon", "bow/crossbow"},  // 8mx
	{0x20786f62, 0, "misc", "quest/horadric_cube"},  // box
	{0x20787236, 2, "weapon", "bow/repeating_crossbow"},  // 6rx
	{0x20787238, 1, "weapon", "bow/repeating_crossbow"},  // 8rx
	{0x20787462, 0, "weapon", "axe/battle_axe"},  // btx
	{0x20796367, 0, "misc", "gem/chipped_topaz"},  // gcy
	{0x20796373, 0, "weapon", "polearm/scythe"},  // scy
	{0x20796562, 0, "misc", "body_part/eye"},  // bey
	{0x2079656b, 0, "misc", "key/skeleton_key"},  // key
	{0x20796571, 0, "misc", "body_part/eye"},  // qey
	{0x20796667, 0, "misc", "gem/flawed_topaz"},  // gfy
	{0x20796c67, 0, "misc", "gem/flawless_topaz"},  // gly
	{0x20797067, 0, "misc", "gem/perfect_topaz"},  // gpy
	{0x20797367, 0, "misc", "gem/topaz"},  // gsy
	{0x207a6373, 0, "misc", "scepter/scepter"},  // scz
	{0x207a6b73, 0, "misc", "gem/perfect_skull"},  // skz
	{0x207a7262, 0, "misc", "body_part/brain"},  // brz
	{0x207a7965, 0, "misc", "body_part/eye"},  // eyz
	{0x207a7978, 0, "misc", "quest/scroll_of_self_resurrect"},  // xyz
	{0x32726337, 2, "weapon", "sword/crystal_sword"},  // 7cr2
	{0x32767161, 0, "misc", "quiver/arrows"},  // aqv2
	{0x32767163, 0, "misc", "quiver/bolts"},  // cqv2
	{0x33767161, 0, "misc", "quiver/arrows"},  // aqv3
	{0x33767163, 0, "misc", "quiver/bolts"},  // cqv3
	{0x61616275, 0, "misc", "key/skeleton_key"},  // ubaa
	{0x6163756c, 0, "misc", "pd2/invluca"},  // luca
	{0x61657669, 0, "misc", "pd2/inv_ear_assassin"},  // ivea
	{0x616d6364, 0, "misc", "pd2/invdiabegg"},  // dcma
	{0x616d6d69, 0, "misc", "pd2/invimma"},  // imma
	{0x616d7075, 0, "misc", "pd2/invupma"},  // upma
	{0x616d7269, 0, "misc", "pd2/invimma_ready"},  // irma
	{0x616d7275, 0, "misc", "pd2/invupma_ready"},  // urma
	{0x616d7472, 0, "misc", "pd2/invvoidstone"},  // rtma
	{0x61726572, 0, "misc", "pd2/invrera"},  // rera
	{0x61726d69, 0, "misc", "pd2/invimra"},  // imra
	{0x61727269, 0, "misc", "pd2/invimra_ready"},  // irra
	{0x61727272, 0, "misc", "pd2/invrera_ready"},  // rrra
	{0x62616275, 0, "misc", "key/skeleton_key"},  // ubab
	{0x6263756c, 0, "misc", "pd2/invlucb"},  // lucb
	{0x62657669, 0, "misc", "pd2/inv_ear_barbarian"},  // iveb
	{0x62667263, 0, "misc", "pd2/invcrfb"},  // crfb
	{0x62726373, 0, "misc", "pd2/scarab"},  // scrb
	{0x63616275, 0, "misc", "key/skeleton_key"},  // ubac
	{0x6363756c, 0, "misc", "pd2/invlucc"},  // lucc
	{0x63667263, 0, "misc", "pd2/invcrfc"},  // crfc
	{0x6463756c, 0, "misc", "pd2/invlucd"},  // lucd
	{0x64657669, 0, "misc", "pd2/inv_ear_druid"},  // ived
	{0x66326d63, 0, "misc", "pd2/invcm2f"},  // cm2f
	{0x666d7472, 0, "misc", "body_part/brain"},  // rtmf
	{0x6677656a, 0, "misc", "pd2/invjewf"},  // jewf
	{0x68667263, 0, "misc", "pd2/invcrfh"},  // crfh
	{0x6c616d6c, 0, "misc", "hammer/horadric_malus"},  // lmal
	{0x6c626364, 0, "misc", "pd2/invdiabblood"},  // dcbl
	{0x6c637074, 0, "weapon", "pd2/invcpl"},  // tpcl
	{0x6c667074, 0, "weapon", "potion/oil_potion"},  // tpfl
	{0x6c677074, 0, "weapon", "potion/rancid_gas_potion"},  // tpgl
	{0x6c6c7074, 0, "weapon", "pd2/invlpl"},  // tpll
	{0x6c76736c, 0, "misc", "pd2/lightsong"},  // lsvl
	{0x6d637074, 0, "weapon", "pd2/invcpm"},  // tpcm
	{0x6d667074, 0, "weapon", "potion/exploding_potion"},  // tpfm
	{0x6d677074, 0, "weapon", "potion/choking_gas_potion"},  // tpgm
	{0x6d6c7074, 0, "weapon", "pd2/invlpm"},  // tplm
	{0x6d746275, 0, "misc", "amulet/amulet"},  // ubtm
	{0x6e657669, 0, "misc", "pd2/inv_ear_necromancer"},  // iven
	{0x6e726d69, 0, "misc", "pd2/invimrn"},  // imrn
	{0x6e727269, 0, "misc", "pd2/invimrn_ready"},  // irrn
	{0x6f686364, 0, "misc", "pd2/invdiabhorn"},  // dcho
	{0x6f6d7472, 0, "misc", "body_part/jawbone"},  // rtmo
	{0x6f736364, 0, "misc", "pd2/invdiabsoul"},  // dcso
	{0x70316d63, 0, "misc", "charm/charm_small"},  // cm1p
	{0x70326d63, 0, "misc", "charm/charm_medium"},  // cm2p
	{0x70336d63, 0, "misc", "charm/charm_large"},  // cm3p
	{0x70657669, 0, "misc", "pd2/inv_ear_paladin"},  // ivep
	{0x70667263, 0, "misc", "pd2/invcrfx"},  // crfp
	{0x706d7075, 0, "misc", "pd2/invcar"},  // upmp
	{0x70707670, 0, "misc", "pd2/invmppvp"},  // pvpp
	{0x726d6c6c, 0, "misc", "pd2/lilithmirror"},  // llmr
	{0x73303172, 0, "misc", "pd2/invrsthul"},  // r10s
	{0x73303272, 0, "misc", "pd2/invrslem"},  // r20s
	{0x73303372, 0, "misc", "pd2/invrsber"},  // r30s
	{0x73313072, 0, "misc", "pd2/invrsel"},  // r01s
	{0x73313172, 0, "misc", "pd2/invrsamn"},  // r11s
	{0x73313272, 0, "misc", "pd2/invrspul"},  // r21s
	{0x73313372, 0, "misc", "pd2/invrsjah"},  // r31s
	{0x73323072, 0, "misc", "pd2/invrseld"},  // r02s
	{0x73323172, 0, "misc", "pd2/invrssol"},  // r12s
	{0x73323272, 0, "misc", "pd2/invrsum"},  // r22s
	{0x73323372, 0, "misc", "pd2/invrscham"},  // r32s
	{0x73333072, 0, "misc", "pd2/invrstir"},  // r03s
	{0x73333172, 0, "misc", "pd2/invrsshael"},  // r13s
	{0x73333272, 0, "misc", "pd2/invrsmal"},  // r23s
	{0x73333372, 0, "misc", "pd2/invrszod"},  // r33s
	{0x73343072, 0, "misc", "pd2/invrsnef"},  // r04s
	{0x73343172, 0, "misc", "pd2/invrsdol"},  // r14s
	{0x73343272, 0, "misc", "pd2/invrsist"},  // r24s
	{0x73353072, 0, "misc", "pd2/invrseth"},  // r05s
	{0x73353172, 0, "misc", "pd2/invrshel"},  // r15s
	{0x73353272, 0, "misc", "pd2/invrsgul"},  // r25s
	{0x73363072, 0, "misc", "pd2/invrsith"},  // r06s
	{0x73363172, 0, "misc", "pd2/invrsio"},  // r16s
	{0x73363272, 0, "misc", "pd2/invrsvex"},  // r26s
	{0x73373072, 0, "misc", "pd2/invrstal"},  // r07s
	{0x73373172, 0, "misc", "pd2/invrslum"},  // r17s
	{0x73373272, 0, "misc", "pd2/invrsohm"},  // r27s
	{0x73383072, 0, "misc", "pd2/invrsral"},  // r08s
	{0x73383172, 0, "misc", "pd2/invrsko"},  // r18s
	{0x73383272, 0, "misc", "pd2/invrslo"},  // r28s
	{0x73393072, 0, "misc", "pd2/invrsort"},  // r09s
	{0x73393172, 0, "misc", "pd2/invrsfal"},  // r19s
	{0x73393272, 0, "misc", "pd2/invrssur"},  // r29s
	{0x73626c67, 0, "misc", "pd2/invgsbds"},  // glbs
	{0x73627067, 0, "misc", "pd2/invgsbes"},  // gpbs
	{0x73637074, 0, "weapon", "pd2/invcps"},  // tpcs
	{0x73657669, 0, "misc", "pd2/inv_ear_sorceress"},  // ives
	{0x73667074, 0, "weapon", "potion/fulminating_potion"},  // tpfs
	{0x73667263, 0, "misc", "pd2/invcrfs"},  // crfs
	{0x73676c67, 0, "misc", "pd2/invgsgds"},  // glgs
	{0x73677067, 0, "misc", "pd2/invgsges"},  // gpgs
	{0x73677074, 0, "weapon", "potion/strangling_gas_potion"},  // tpgs
	{0x736c6b73, 0, "misc", "pd2/invskls"},  // skls
	{0x736c7074, 0, "weapon", "pd2/invlps"},  // tpls
	{0x73726c67, 0, "misc", "pd2/invgsrds"},  // glrs
	{0x73727067, 0, "misc", "pd2/invgsres"},  // gprs
	{0x73737763, 0, "misc", "pd2/invcwss"},  // cwss
	{0x73737769, 0, "misc", "pd2/invforcemap"},  // iwss
	{0x73767067, 0, "misc", "pd2/invgsves"},  // gpvs
	{0x73767a67, 0, "misc", "pd2/invgsvds"},  // gzvs
	{0x73776c67, 0, "misc", "pd2/invgswds"},  // glws
	{0x73777067, 0, "misc", "pd2/invgswes"},  // gpws
	{0x73796c67, 0, "misc", "pd2/invgsyds"},  // glys
	{0x73797067, 0, "misc", "pd2/invgsyes"},  // gpys
	{0x737a6b73, 0, "misc", "pd2/invskzs"},  // skzs
	{0x74726f66, 0, "misc", "pd2/fortify"},  // fort
	{0x75667263, 0, "misc", "pd2/invcrfu"},  // crfu
	{0x756f6373, 0, "misc", "pd2/invscou"},  // scou
	{0x76667263, 0, "misc", "pd2/invcrfv"},  // crfv
	{0x766d7472, 0, "misc", "pd2/invvoidsplinter"},  // rtmv
	{0x77657669, 0, "misc", "pd2/inv_ear_warlock"},  // ivew
	{0x786f626c, 0, "misc", "pd2/invlbox"},  // lbox
	{0x79656b72, 0, "misc", "pd2/invskelkey"},  // rkey
	{0x7a657669, 0, "misc", "pd2/inv_ear_amazon"},  // ivez
};

}  // namespace item_art
