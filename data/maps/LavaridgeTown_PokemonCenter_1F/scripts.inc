LavaridgeTown_PokemonCenter_1F_MapScripts::
	map_script MAP_SCRIPT_ON_TRANSITION, CrescentIsland_OnTransition
	.byte 0

CrescentIsland_OnTransition:
	setrespawn HEAL_LOCATION_LAVARIDGE_TOWN
	end

Chansey_battle::
	trainerbattle_single TRAINER_NURSE, Chansey_gText_BrawlyDefeat, Chansey_gText_BrawlyDefeat, Chansey_AfterBattle
	end

Chansey_AfterBattle:
	setspeaker SP_NAME_SOUL
	shownpcpic2 4, 208, 127, 0
	msgbox Chansey_gText_BrawlyDefeat_2, MSGBOX_AUTOCLOSE
	hidenpc2
	setspeaker SP_NAME_NONE
	removeobject 1
	setflag FLAG_UNUSED_0x1E3
	fadescreen FADE_TO_BLACK
	givemon SPECIES_CHANSEY, 20, ITEM_LIFE_ORB, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 31, 31, 31, 31, 31, 31, MOVE_PLAY_ROUGH, MOVE_SHADOW_SNEAK, MOVE_CRUNCH, MOVE_FIRE_FANG, FALSE
	blacktext 0xe0, 50, Chansey_PokemonCenter_MSG_1
	closeblacktext
	fadescreen FADE_FROM_BLACK
	end

Chansey_gText_BrawlyDefeat:
	@ .string "……$"
	.string "… … …$"

Chansey_gText_BrawlyDefeat_2:
	@ .string "吉利蛋无法治愈\n暗古神坛带来的瘴气……$"
	.string "Chansey cannot cure\nthe miasma brought by the Dark Ancient Altar…$"

Chansey_PokemonCenter_MSG_1:
	@ .string "猩红厄运蛋加入了队伍。$"
	.string "Calamisey joined the party.$"
