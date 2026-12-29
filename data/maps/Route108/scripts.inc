Route108_MapScripts::
	map_script MAP_SCRIPT_ON_FRAME_TABLE, Route108_OnEnter
	.byte 0

Route108_OnEnter:
	map_script_2 VAR_DEWFORD_TOWN_STATE, 0, Route108_01
	.2byte 0

Route108_01:
	applymovement LOCALID_PLAYER, Player_Movement_4
	waitmovement LOCALID_PLAYER
	delay 60
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	setvar VAR_DEWFORD_TOWN_STATE, 1
	namebox Route108_LuoXi
	msgbox Route108_Text_FADE_TO_BLACK, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	setrespawn HEAL_LOCATION_ROUTE108
	end

EventScript_Note_TrainerCard::
	lock
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox Text_TrainerBag, MSGBOX_DEFAULT
	hidenamebox
	fadescreen FADE_TO_BLACK
	msgbox Text_TrainerCard, MSGBOX_DEFAULT
	fadescreen FADE_FROM_BLACK
	namebox Route108_LuoXi
	msgbox Text_TrainerResult, MSGBOX_DEFAULT
	hidenamebox
	hidenpc2
	hidemonpic
	removeobject 8
	setflag FLAG_TrainerCard
	setflag FLAG_SYS_POKEMON_GET
	setflag FLAG_RECEIVED_RUNNING_SHOES
	setflag FLAG_SYS_B_DASH
	setvar VAR_BAG, 1
	release
	end

Route108_Text_FADE_TO_BLACK:
	@ .string "这是哪儿，一转眼就……\n嘶！头好痛，\l……喉咙里……有一股血腥味……$"
	.string "Where am I? In the blink of an eye...\nNgh! My head hurts so much...\l...There's the taste of blood... in my throat...$"

Text_TrainerBag:
	@ .string "这是什么？\n上面有暗红色的痕迹……$"
	.string "What is this?\nThere are dark red stains on it...$"

Text_TrainerCard:
	@ .string "(找到了一张带有名字的卡片)$"
	.string "(Found a card with a name written on it.)$"

Text_TrainerResult:
	@ .string "上面有我的照片，写着洛汐的名\n字……$"
	.string "It has my photo on it, with the name\nLuoxi written underneath...$"

Trigger_Bag_1::
	applymovement LOCALID_PLAYER, Player_Movement_2
	waitmovement LOCALID_PLAYER
	compare VAR_BAG, 1
	goto_if_ne EventScript_Note_TrainerCard
	end

Trigger_Bag_2::
	applymovement LOCALID_PLAYER, Player_Movement_3
	waitmovement LOCALID_PLAYER
	compare VAR_BAG, 1
	goto_if_ne EventScript_Note_TrainerCard
	end

Player_Movement_2:
	walk_left
	walk_down
	step_end

Player_Movement_3:
	walk_left
	face_down
	step_end

Player_Movement_4:
	face_left
	delay_16
	delay_16
	delay_16
	face_right
	delay_16
	delay_16
	delay_16
	face_down
	delay_16
	delay_16
	delay_16
	step_end

Route108_EventScript_Jerome::
	trainerbattle_single TRAINER_JEROME, Route108_Text_JeromeIntro, Route108_Text_JeromeDefeated
	msgbox Route108_Text_JeromePostBattle, MSGBOX_AUTOCLOSE
	end

Route108_EventScript_Matthew::
	trainerbattle_single TRAINER_MATTHEW, Route108_Text_MatthewIntro, Route108_Text_MatthewDefeated
	msgbox Route108_Text_MatthewPostBattle, MSGBOX_AUTOCLOSE
	end

Route108_EventScript_Tara::
	trainerbattle_single TRAINER_TARA, Route108_Text_TaraIntro, Route108_Text_TaraDefeated
	msgbox Route108_Text_TaraPostBattle, MSGBOX_AUTOCLOSE
	end

Route108_EventScript_Missy::
	trainerbattle_single TRAINER_MISSY, Route108_Text_MissyIntro, Route108_Text_MissyDefeated
	msgbox Route108_Text_MissyPostBattle, MSGBOX_AUTOCLOSE
	end

Route108_EventScript_Carolina::
	trainerbattle_single TRAINER_CAROLINA, Route108_Text_CarolinaIntro, Route108_Text_CarolinaDefeated
	msgbox Route108_Text_CarolinaPostBattle, MSGBOX_AUTOCLOSE
	end

Route108_EventScript_Cory::
	shownpc 0, 200, 83
	shownpcpic2 0, 32, 83, 0
	msgbox Route108_Text_FADE_TO_BLACK, MSGBOX_AUTOCLOSE
	hidemonpic
	hidenpc2
	end

Route108_EventScript_CoryRegisterMatchCallAfterBattle::
	special PlayerFaceTrainerAfterBattle
	waitmovement 0
	msgbox Route108_Text_CoryRegister, MSGBOX_DEFAULT
	register_matchcall TRAINER_CORY_1
	release
	end

Route108_EventScript_CoryRematch::
	trainerbattle_rematch TRAINER_CORY_1, Route108_Text_CoryRematchIntro, Route108_Text_CoryRematchDefeated
	msgbox Route108_Text_CoryRematchPostBattle, MSGBOX_AUTOCLOSE
	end

Route108_EventScript_1::
	checkflag FLAG_UNUSED_0x04A
	call_if TRUE, Route108_EventScript_2
	setvar VAR_ROUTE129_STATE, 1
	end

Route108_EventScript_2:
	applymovement LOCALID_PLAYER, Player_Movement_5
	waitmovement LOCALID_PLAYER
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox Route108_MSG_1, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	applymovement LOCALID_PLAYER, Player_Movement_6
	waitmovement LOCALID_PLAYER
	fadescreen FADE_TO_BLACK
	playse SE_M_DIVE
	applymovement LOCALID_PLAYER, Player_Movement_7
	waitmovement LOCALID_PLAYER
	fadescreen FADE_FROM_BLACK
	addobject 9, MAP_ROUTE108
	setobjectxy 9, 13, 9
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox Route108_MSG_2, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	fadescreen FADE_TO_BLACK
	blacktext 0xe0, 50, Route108_MSG_3
	closeblacktext
	fadescreen FADE_FROM_BLACK
	setflag FLAG_UNUSED_0x265
	addvar VAR_EVENT_COUNTER, 1
	setvar VAR_ROUTE129_STATE, 1
	end

Player_Movement_5:
	face_down
	step_end

Route108_MSG_1:
	@ .string "应该是这里了……\n难道在河里？\l我下去看看……$"
	.string "This should be the spot...\nCould it be in the river?\lLet me go down and take a look...$"

Player_Movement_6:
	jump_down
	step_end

Player_Movement_7:
	walk_up
	face_left
	step_end

Route108_MSG_2:
	@ .string "…………………………\n这就是我人生最终的模样吗……$"
	.string "..........\nSo this is how my life ended...$"

Route108_MSG_3:
	@ .string "声音:去暗古神坛……去那里可以……$"
	.string "Voice: Go to the Dark Ancient Altar... Going there, you can...$"
