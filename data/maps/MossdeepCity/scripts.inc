MossdeepCity_MapScripts::
	.byte 0

MossdeepCity_Kaiyi_L::
	applymovement LOCALID_PLAYER, MossdeepCity_Move_4
	waitmovement LOCALID_PLAYER
	goto MossdeepCity_Kaiyi
	end

MossdeepCity_Kaiyi_R::
	applymovement LOCALID_PLAYER, MossdeepCity_Move_5
	waitmovement LOCALID_PLAYER
	goto MossdeepCity_Kaiyi
	end

MossdeepCity_Move_5:
	walk_up
	walk_up
	walk_up
	walk_up
	walk_left
	walk_left
	walk_left
	walk_left
	face_down
	step_end

MossdeepCity_Move_4:
	walk_up
	walk_up
	walk_up
	walk_up
	walk_right
	walk_right
	walk_right
	walk_right
	face_down
	step_end

MossdeepCity_Kaiyi:
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox MossdeepCity_MSG_1, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	shownpc 1, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Kaiyi_MSG
	msgbox MossdeepCity_MSG_2, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	playbgm MUS_SLATEPORT, TRUE
	fadescreen FADE_TO_BLACK
	setvar 0x8004, 13
	special ShowCG
	waitstate
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox MossdeepCity_MSG_3, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	shownpc 1, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Kaiyi_MSG
	msgbox MossdeepCity_MSG_4, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox MossdeepCity_MSG_5, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	fadescreen FADE_TO_BLACK
	setvar 0x8004, 12
	special ShowCG
	waitstate
	end

MossdeepCity_MSG_1:
	@ .string "凯伊……这是哪儿？$"
	.string "Kaiyi... where are we?$"

MossdeepCity_MSG_2:
	@ .string "我也不清楚，\n或许是死后的世界吧……\l你看这个,\l触摸它就能看到画面……\l那是关于GHOST的起源……$"
	.string "I'm not sure either--\nmaybe it's the world after death...\lLook at this.\lIf you touch it, you can see visions...\lThey're about the origin of GHOST...$"

MossdeepCity_MSG_3:
	@ .string "那个少年……\n看起来好像一个人……\l也是银白色的头发，\l在我与你见面之前，\l但我记不清了，\l他是谁来着……$"
	.string "That boy...\nhe looks like someone I know...\lSilver-white hair too,\lfrom before I met you,\lbut I can't remember\lwho he was...$"

MossdeepCity_MSG_4:
	@ .string "不管怎么说，\n这不重要了。\l你之前在暗古神坛\l说的话我都听到了，\l我们来世一定要在一起啊！$"
	.string "Either way,\nit doesn't matter anymore.\lI heard everything you said\lat the Dark Ancient Altar.\lIn our next life, let's be together for sure!$"

MossdeepCity_MSG_5:
	@ .string "嗯~$"
	.string "Mm~$"

MossdeepCity_1::
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox MossdeepCity_MSG_6, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	setvar VAR_ROUTE132_STATE, 1
	end

MossdeepCity_MSG_6:
	@ .string "这是哪儿……\n我记得我应该是跟凯伊跳下了……$"
	.string "Where is this...\nI remember jumping down with Kaiyi...$"

MossdeepCity_2::
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox MossdeepCity_MSG_7, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	applymovement LOCALID_PLAYER, MossdeepCity_Move_2
	waitmovement LOCALID_PLAYER
	end

MossdeepCity_3::
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox MossdeepCity_MSG_7, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	applymovement LOCALID_PLAYER, MossdeepCity_Move_1
	waitmovement LOCALID_PLAYER
	end

MossdeepCity_MSG_7:
	@ .string "好像不是往这边走的……$"
	.string "It doesn't feel like I should go this way...$"

MossdeepCity_Move_2:
	walk_right
	step_end

MossdeepCity_Move_1:
	walk_left
	step_end

MossdeepCity_4::
	shownpc 0, 208, 127
	shownpcpic2 4, 208, 127, 0
	namebox Route108_LuoXi
	msgbox MossdeepCity_MSG_7, MSGBOX_AUTOCLOSE
	hidenamebox
	hidenpc2
	hidemonpic
	applymovement LOCALID_PLAYER, MossdeepCity_Move_3
	waitmovement LOCALID_PLAYER
	end

MossdeepCity_Move_3:
	walk_down
	step_end
