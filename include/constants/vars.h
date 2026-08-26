#ifndef GUARD_CONSTANTS_VARS_H
#define GUARD_CONSTANTS_VARS_H

#define VARS_START 0x4000

// temporary vars
// The first 0x10 vars are are temporary--they are cleared every time a map is loaded.
#define TEMP_VARS_START            0x4000
#define VAR_TEMP_0                 (TEMP_VARS_START + 0x0)
#define VAR_TEMP_1                 (TEMP_VARS_START + 0x1)
#define VAR_TEMP_2                 (TEMP_VARS_START + 0x2)
#define VAR_TEMP_3                 (TEMP_VARS_START + 0x3)
#define VAR_TEMP_4                 (TEMP_VARS_START + 0x4)
#define VAR_TEMP_5                 (TEMP_VARS_START + 0x5)
#define VAR_TEMP_6                 (TEMP_VARS_START + 0x6)
#define VAR_TEMP_7                 (TEMP_VARS_START + 0x7)
#define VAR_TEMP_8                 (TEMP_VARS_START + 0x8)
#define VAR_TEMP_9                 (TEMP_VARS_START + 0x9)
#define VAR_TEMP_A                 (TEMP_VARS_START + 0xA)
#define VAR_TEMP_B                 (TEMP_VARS_START + 0xB)
#define VAR_TEMP_C                 (TEMP_VARS_START + 0xC)
#define VAR_TEMP_D                 (TEMP_VARS_START + 0xD)
#define VAR_TEMP_E                 (TEMP_VARS_START + 0xE)
#define VAR_TEMP_F                 (TEMP_VARS_START + 0xF)
#define TEMP_VARS_END              VAR_TEMP_F

// object gfx id vars
// These 0x10 vars are used to dynamically control a map object's sprite.
// For example, the rival's sprite id is dynamically set based on the player's gender.
// See VarGetObjectEventGraphicsId().
#define VAR_OBJ_GFX_ID_0           0x4010
#define VAR_OBJ_GFX_ID_1           0x4011
#define VAR_OBJ_GFX_ID_2           0x4012
#define VAR_OBJ_GFX_ID_3           0x4013
#define VAR_OBJ_GFX_ID_4           0x4014
#define VAR_OBJ_GFX_ID_5           0x4015
#define VAR_OBJ_GFX_ID_6           0x4016
#define VAR_OBJ_GFX_ID_7           0x4017
#define VAR_OBJ_GFX_ID_8           0x4018
#define VAR_OBJ_GFX_ID_9           0x4019
#define VAR_OBJ_GFX_ID_A           0x401A
#define VAR_OBJ_GFX_ID_B           0x401B
#define VAR_OBJ_GFX_ID_C           0x401C
#define VAR_OBJ_GFX_ID_D           0x401D
#define VAR_OBJ_GFX_ID_E           0x401E
#define VAR_OBJ_GFX_ID_F           0x401F

// general purpose vars
#define VAR_RECYCLE_GOODS                                0x4020
#define VAR_REPEL_STEP_COUNT                             0x4021
#define VAR_ICE_STEP_COUNT                               0x4022
#define VAR_STARTER_MON                                  0x4023 // 0=Treecko, 1=Torchic, 2=Mudkip
#define VAR_MIRAGE_RND_H                                 0x4024
#define VAR_MIRAGE_RND_L                                 0x4025
#define VAR_SECRET_BASE_MAP                              0x4026
#define VAR_CYCLING_ROAD_RECORD_COLLISIONS               0x4027
#define VAR_CYCLING_ROAD_RECORD_TIME_L                   0x4028
#define VAR_CYCLING_ROAD_RECORD_TIME_H                   0x4029
#define VAR_FRIENDSHIP_STEP_COUNTER                      0x402A
#define VAR_POISON_STEP_COUNTER                          0x402B
#define VAR_RESET_RTC_ENABLE                             0x402C
#define VAR_ENIGMA_BERRY_AVAILABLE                       0x402D
#define VAR_WONDER_NEWS_COUNTER                          0x402E

#define VAR_FRONTIER_MANIAC_FACILITY                     0x402F
#define VAR_FRONTIER_GAMBLER_CHALLENGE                   0x4030
#define VAR_FRONTIER_GAMBLER_SET_CHALLENGE               0x4031
#define VAR_FRONTIER_GAMBLER_AMOUNT_BET                  0x4032
#define VAR_FRONTIER_GAMBLER_STATE                       0x4033

#define VAR_DEOXYS_ROCK_STEP_COUNT                       0x4034
#define VAR_DEOXYS_ROCK_LEVEL                            0x4035
#define VAR_PC_BOX_TO_SEND_MON                           0x4036
#define VAR_ABNORMAL_WEATHER_LOCATION                    0x4037
#define VAR_ABNORMAL_WEATHER_STEP_COUNTER                0x4038
#define VAR_SHOULD_END_ABNORMAL_WEATHER                  0x4039
#define VAR_FARAWAY_ISLAND_STEP_COUNTER                  0x403A
#define VAR_REGICE_STEPS_1                               0x403B
#define VAR_REGICE_STEPS_2                               0x403C
#define VAR_REGICE_STEPS_3                               0x403D
#define VAR_ALTERING_CAVE_WILD_SET                       0x403E
#define VAR_DISTRIBUTE_EON_TICKET                        0x403F // This var is read and written, but is always zero. The only way to obtain the Eon Ticket in Emerald is via Record Mixing
#define VAR_DAYS                                         0x4040
#define VAR_FANCLUB_FAN_COUNTER                          0x4041
#define VAR_FANCLUB_LOSE_FAN_TIMER                       0x4042
#define VAR_DEPT_STORE_FLOOR                             0x4043
#define VAR_TRICK_HOUSE_LEVEL                            0x4044
#define VAR_POKELOT_PRIZE_ITEM                           0x4045
#define VAR_NATIONAL_DEX                                 0x4046
#define VAR_SEEDOT_SIZE_RECORD                           0x4047
#define VAR_ASH_GATHER_COUNT                             0x4048
#define VAR_BIRCH_STATE                                  0x4049
#define VAR_CRUISE_STEP_COUNT                            0x404A
#define VAR_POKELOT_RND1                                 0x404B
#define VAR_POKELOT_RND2                                 0x404C
#define VAR_POKELOT_PRIZE_PLACE                          0x404D
#define VAR_PLATES_BIT                                   0x404E // 用于设置石板的获得情况，每个bit代表一种石板
#define VAR_LOTAD_SIZE_RECORD                            0x404F

// 神奥编年史从这里开始使用
#define VAR_LITTLEROOT_TOWN_STATE                        0x4050 // 陷阱脚本触发位置变量，用于在多并列陷阱脚本中、判断玩家触发了哪个
                                                                // 可能会有其他用途
#define VAR_OLDALE_TOWN_STATE                            0x4051 // 陷阱、2类地图头脚本变量(主线)
                                                                // 0：开场黑屏，开头节目1(显示电视屏幕)
                                                                //    填充(后面)
                                                                // 1：双叶镇(主角家2F)，开头节目2(节目结束语)
                                                                // 2：双叶镇(主角家2F)，劲敌初次见面
                                                                // 3：双叶镇(主角家1F)，刚下楼妈妈告知劲敌来了
                                                                // 4：双叶镇(主角家1F)，出门前妈妈告知不要进草丛
                                                                // 5：双叶镇，劲敌家门口与劲敌碰面
                                                                // 6：双叶镇(劲敌家2F)，和劲敌见面
                                                                // 7：201号道路，和山梨博士见面
                                                                // 8：双叶镇(主角家1F)，获得宝可梦回家后、主角和妈妈交谈并获得跑步鞋
                                                                // 9：201号道路，和劲敌组队去心齐湖
                                                                // 10：心齐湖畔，劲敌和主角进入心齐湖
                                                                // 11：心齐湖，主角和劲敌遇见赤日
                                                                // 12：真砂镇，小光/明辉带领玩家前往研究所、并遇见劲敌
                                                                // 13：真砂镇研究所，山梨博士给图鉴
                                                                // 14：真砂镇，小光/明辉带主角认识宝可梦中心和商店
                                                                // 15：202号道路：小光/明辉教主角如何收服宝可梦
                                                                // 16：祝庆市，和小光/明辉对战，对战后将小光/明辉主角带去训练家学校，中途遇见国际警察帅哥
                                                                // 17：祝庆市，遇到宝可表公司社长
                                                                // 18：203号道路，和劲敌对战
                                                                // 19：黑金闸口(1F)，登山客赠送秘传学习器碎岩
                                                                // 20：黑金市，NPC带主角去黑金道馆
                                                                // 21：黑金市(靠近黑金闸口处)：获得煤炭徽章的主角遇见劲敌
                                                                // 22：祝庆市：获得煤炭徽章的主角回到祝庆市时遇见帅哥
                                                                // 23：祝庆市，主角和小光/明辉组队，与两名银河队手下进行多人对战
                                                                // 24：205号道路，小女孩请求主角救出她被困在发电厂的爸爸
                                                                // 25：花苑花田，主角击败银河队手下，获得发电厂钥匙
                                                                // 26：山谷发电厂，银河队手下见到主角进入发电厂后，跑去汇报伙星
                                                                // 27：山谷发电厂，主角和伙星对战，之后小女孩和爸爸重逢
                                                                // 28：山谷发电厂外，主角遇见前来的帅哥，帅哥得知主角击败了银河队
                                                                // 29：百代森林(入口)，芽米想和主角同行
                                                                // 30：百代森林(入口)：主角想离开时芽米停止跟随主角
                                                                //     百代森林(出口)：主角和芽米到达百代森林的出口，芽米赠送安抚之铃并离开
                                                                // 31：百代市，劲敌带玩家参观宝可梦雕像，中途遇见赤日
                                                                // 32：百代市，竹兰赠送HM3"居合劈"
                                                                // 33：银河百代大楼(1F)，帅哥解除伪装、告诉主角银河队大楼应该怎么走
                                                                // 34：百代市(自行车店门口)，完成"银河百代大楼"剧情后，竹兰赠送主角波克比的蛋
                                                                // 35：207号道路，和小光/明辉对战，对战后小光/明辉赠送宝可表应用"探宝器"
                                                                // 36：天冠山(1F)(207号道路到208号道路处)，主角遇见赤日
                                                                // 37：家缘市，主角遇见蜜蜜
                                                                // 38：家缘市(东闸门)，和劲敌对战
                                                                // 39：帷幕市(帷幕道馆门口)，和小光/明辉对战，对战后吉宪从帷幕道馆中走出
                                                                // 40：帷幕市(帷幕道馆门口)，小光/明辉告知主角银河队抢走了她/他的图鉴
                                                                // 41：帷幕市(银河仓库)，帅哥发现TM02"飞天"[1.2版到这里截止]
                                                                //

#define VAR_DEWFORD_TOWN_STATE                           0x4052 // 1、3、4类地图头脚本变量，作用包括：设置人物位置与朝向、地图块、地图音乐等
                                                                // setobjectxyperm在3类地图头中使用
                                                                // setobjectmovementtype在3类地图头中使用
                                                                // turnobject在4类地图头中使用
                                                                // 0：双叶镇主角家2F，主角开场在家里面朝上，bgm为电视节目音乐
                                                                // 1：填充
                                                                // 2：双叶镇主角家1F，主角获得宝可梦回家后面朝上、妈妈移动到厨房
                                                                // 3：心齐湖，主角初次进入时面朝上
                                                                // 4：真砂镇研究所，主角初次进入时面朝上
                                                                // 5：真砂镇，主角获得图鉴走出研究所后、小光/明辉面朝上
                                                                // 6：山谷发电厂(室外)，setmetatile使得发电厂门上锁
                                                                // 7：山谷发电厂(室内)，银河队占领期间bgm设置为银河百代大楼bgm
                                                                // 8：银河百代大楼，完成剧情前bgm设置成专用bgm
                                                                // 9：帷幕市，小光/明辉的行走图移动到银河仓库处
                                                                // 10：帷幕市(银河仓库)，
                                                                // 11：

#define VAR_LAVARIDGE_TOWN_STATE                         0x4053 // 拦路变量(主线)
                                                                // 0：双叶镇，主角尚未去劲敌家、就前往201号道路的拦路
                                                                // 1：201号道路，拿宝可梦前主角不能离开
                                                                // 2：201号道路，前往心齐湖时主角不能进入草丛、返回双叶镇
                                                                // 3：202号道路，主角尚未回家告知妈妈的话、小光/明辉前来拦路
                                                                // 4：祝庆市，没去过训练家学校的话、不能前往203号道路
                                                                // 5：祝庆市，没完成宝可表活动前的话、不能前往203号道路
                                                                // 6：205号道路，主角完成山谷发电厂剧情前、银河队手下不让主角往百代森林走
                                                                // 7：填充
                                                                // 8：百代市，不拿波克比的蛋就不能进自行车店
                                                                // 9：帷幕市，获得铺石徽章前，银河队手下在银河仓库前拦路
                                                                // 10：

#define VAR_CURRENT_SECRET_BASE                          0x4054 // was probably allocated for VAR_FALLARBOR_TOWN_STATE at one point

#define VAR_PKMN_MART_ITEMS                              0x4055 // 记录游戏进度的变量
                                                                // 已有用途：友好商店能购买商品的判断，道馆向导送东西的地图头脚本
                                                                // 0：捕捉教学前
                                                                // 1：捕捉教学后，拥有1个徽章前(黑金道馆向导赠送饮料)
                                                                // 2：捕捉教学后，拥有1个徽章前
                                                                // 3：拥有1个徽章后，拥有2个徽章前(百代道馆向导赠送饮料)
                                                                // 4：拥有1个徽章后，拥有2个徽章前
                                                                // 5：拥有2个徽章后，拥有3个徽章前(帷幕道馆向导赠送饮料)
                                                                // 6：拥有2个徽章后，拥有3个徽章前
                                                                // 7：拥有3个徽章后，拥有4个徽章前(野原道馆向导赠送饮料)
                                                                // 8：拥有3个徽章后，拥有4个徽章前
                                                                // 9：拥有4个徽章后，拥有5个徽章前(家缘道馆向导赠送饮料)
                                                                // 10：拥有4个徽章后，拥有5个徽章前
                                                                // 11：拥有5个徽章后，拥有6个徽章前(水脉道馆向导赠送饮料)
                                                                // 12：拥有5个徽章后，拥有6个徽章前
                                                                // 13：拥有6个徽章后，拥有7个徽章前(雪峰道馆向导赠送饮料)
                                                                // 14：拥有6个徽章后，拥有7个徽章前
                                                                // 15：拥有7个徽章后，拥有8个徽章前(滨海道馆向导赠送饮料)
                                                                // 16：拥有7个徽章后，拥有8个徽章前
                                                                // 17：拥有8个徽章后，完成一周目前
                                                                // 18：完成一周目后

#define VAR_TRANSITION_MUGSHOT                           0x4056 // 对战前动画人物头像
                                                                // 【暂时这么设置，以后可能会改成其他变量】
#define VAR_PETALBURG_CITY_STATE                         0x4057 // 记录一些事件触发次数的变量，如特定NPC的对话次数等
                                                                // 【暂时这么设置，以后可能会改成其他变量】
#define VAR_TIME_OF_DAY                                  0x4058 // 一天时间段变量
#define VAR_MSGBOX_PAL                                   0x4059 // 对话框色板变量
                                                                // 0：普通
                                                                // 1：绿色
                                                                // 2：棕色
                                                                // 3：灰色
                                                                // 4：蓝色
#define VAR_RUSTBORO_CITY_STATE                          0x405A // 记录组队NPC投球图的变量
#define VAR_FORTREE_CITY_STATE                           0x405B // 记录组队NPC训练家ID的变量
#define VAR_LILYCOVE_CITY_STATE                          0x405C // 陷阱、2类地图头脚本变量(非主线)
                                                                // 0：祝庆市，GTS前的拦路【暂用VAR_MOSSDEEP_CITY_STATE】
                                                                // 1：家缘市(华丽大赛会场)，第1次进入时遇到妈妈
                                                                // 【暂时这么设置，以后可能会改成其他变量】
#define VAR_MOSSDEEP_CITY_STATE                          0x405D // 永久拦路变量
#define VAR_SOOTOPOLIS_CITY_STATE                        0x405E // 花岩怪捕捉剧情，记录NPC的对话次数
                                                                // 【暂时这么设置，以后可能会改成其他变量】
#define VAR_EVER_GRANDE_CITY_STATE                       0x405F // 宝可梦报社每日需要展示的宝可梦种类
                                                                // 【暂时这么设置，以后可能会改成其他变量】
#define VAR_ROUTE101_STATE                               0x4060 // 原版中用于101号道路的"解救小田卷博士"剧情，也在debug菜单中使用。故跳过
#define VAR_ROUTE102_STATE                               0x4061 // 记录玩家已获得未知图腾的种数
                                                                // 【暂时这么设置，以后可能会改成其他变量】

#define VAR_ROUTE103_STATE                               0x4062 // Unused Var
#define VAR_ROUTE104_STATE                               0x4063
#define VAR_ROUTE105_STATE                               0x4064 // Unused Var
#define VAR_ROUTE106_STATE                               0x4065 // Unused Var
#define VAR_ROUTE107_STATE                               0x4066 // Unused Var
#define VAR_ROUTE108_STATE                               0x4067 // Unused Var
#define VAR_ROUTE109_STATE                               0x4068 // Unused Var
#define VAR_ROUTE110_STATE                               0x4069
#define VAR_ROUTE111_STATE                               0x406A // Unused Var
#define VAR_ROUTE112_STATE                               0x406B // Unused Var
#define VAR_ROUTE113_STATE                               0x406C // Unused Var
#define VAR_ROUTE114_STATE                               0x406D // Unused Var
#define VAR_ROUTE115_STATE                               0x406E // Unused Var
#define VAR_ROUTE116_STATE                               0x406F
#define VAR_ROUTE117_STATE                               0x4070 // Unused Var
#define VAR_ROUTE118_STATE                               0x4071
#define VAR_ROUTE119_STATE                               0x4072
#define VAR_ROUTE120_STATE                               0x4073 // Unused Var
#define VAR_ROUTE121_STATE                               0x4074
#define VAR_ROUTE122_STATE                               0x4075 // Unused Var
#define VAR_ROUTE123_STATE                               0x4076 // Unused Var
#define VAR_ROUTE124_STATE                               0x4077 // Unused Var
#define VAR_ROUTE125_STATE                               0x4078 // Unused Var
#define VAR_ROUTE126_STATE                               0x4079 // Unused Var
#define VAR_ROUTE127_STATE                               0x407A // Unused Var
#define VAR_ROUTE128_STATE                               0x407B
#define VAR_ROUTE129_STATE                               0x407C // Unused Var
#define VAR_ROUTE130_STATE                               0x407D // Unused Var
#define VAR_ROUTE131_STATE                               0x407E // Unused Var
#define VAR_ROUTE132_STATE                               0x407F // Unused Var
#define VAR_ROUTE133_STATE                               0x4080 // Unused Var
#define VAR_ROUTE134_STATE                               0x4081 // Unused Var
#define VAR_LITTLEROOT_HOUSES_STATE_MAY                  0x4082
#define VAR_UNUSED_0x4083                                0x4083 // 记录山间小屋咖啡馆选择的饮品种类(VAR_UNUSED_0x4083)
                                                                // 【暂时这么设置，可能换用VAR_0x8004变量】
#define VAR_BIRCH_LAB_STATE                              0x4084
#define VAR_PETALBURG_GYM_STATE                          0x4085 // 0-1: Wally tutorial, 2-6: 0-4 badges, 7: Defeated Norman, 8: Rematch Norman
#define VAR_CONTEST_HALL_STATE                           0x4086
#define VAR_CABLE_CLUB_STATE                             0x4087
#define VAR_CONTEST_TYPE                                 0x4088
#define VAR_SECRET_BASE_INITIALIZED                      0x4089
#define VAR_CONTEST_PRIZE_PICKUP                         0x408A
#define VAR_UNUSED_0x408B                                0x408B // 记录甜甜蜜树的id
                                                                // 【暂时这么设置，可能换用VAR_0x8004变量】
#define VAR_LITTLEROOT_HOUSES_STATE_BRENDAN              0x408C
#define VAR_LITTLEROOT_RIVAL_STATE                       0x408D
#define VAR_BOARD_BRINEY_BOAT_STATE                      0x408E
#define VAR_DEVON_CORP_3F_STATE                          0x408F
#define VAR_BRINEY_HOUSE_STATE                           0x4090
#define VAR_UNUSED_0x4091                                0x4091 // Unused Var
#define VAR_LITTLEROOT_INTRO_STATE                       0x4092
#define VAR_MAUVILLE_GYM_STATE                           0x4093
#define VAR_LILYCOVE_MUSEUM_2F_STATE                     0x4094
#define VAR_LILYCOVE_FAN_CLUB_STATE                      0x4095
#define VAR_BRINEY_LOCATION                              0x4096
#define VAR_INIT_SECRET_BASE                             0x4097
#define VAR_PETALBURG_WOODS_STATE                        0x4098
#define VAR_LILYCOVE_CONTEST_LOBBY_STATE                 0x4099
#define VAR_RUSTURF_TUNNEL_STATE                         0x409A
#define VAR_UNUSED_0x409B                                0x409B // Unused Var
#define VAR_ELITE_4_STATE                                0x409C
#define VAR_UNUSED_0x409D                                0x409D // Unused Var
#define VAR_MOSSDEEP_SPACE_CENTER_STAIR_GUARD_STATE      0x409E
#define VAR_MOSSDEEP_SPACE_CENTER_STATE                  0x409F
#define VAR_SLATEPORT_HARBOR_STATE                       0x40A0
#define VAR_UNUSED_0x40A1                                0x40A1 // Unused var
#define VAR_SEAFLOOR_CAVERN_STATE                        0x40A2
#define VAR_CABLE_CAR_STATION_STATE                      0x40A3
#define VAR_SAFARI_ZONE_STATE                            0x40A4  // 0: In or out of SZ, 1: Player exiting SZ, 2: Player entering SZ
#define VAR_TRICK_HOUSE_BEING_WATCHED_STATE              0x40A5
#define VAR_TRICK_HOUSE_FOUND_TRICK_MASTER               0x40A6
#define VAR_TRICK_HOUSE_ENTRANCE_STATE                   0x40A7
#define VAR_UNUSED_0x40A8                                0x40A8 // Unused Var
#define VAR_CYCLING_CHALLENGE_STATE                      0x40A9
#define VAR_SLATEPORT_MUSEUM_1F_STATE                    0x40AA
#define VAR_TRICK_HOUSE_PUZZLE_1_STATE                   0x40AB
#define VAR_TRICK_HOUSE_PUZZLE_2_STATE                   0x40AC
#define VAR_TRICK_HOUSE_PUZZLE_3_STATE                   0x40AD
#define VAR_TRICK_HOUSE_PUZZLE_4_STATE                   0x40AE
#define VAR_TRICK_HOUSE_PUZZLE_5_STATE                   0x40AF
#define VAR_TRICK_HOUSE_PUZZLE_6_STATE                   0x40B0
#define VAR_TRICK_HOUSE_PUZZLE_7_STATE                   0x40B1
#define VAR_TRICK_HOUSE_PUZZLE_8_STATE                   0x40B2
#define VAR_WEATHER_INSTITUTE_STATE                      0x40B3
#define VAR_SS_TIDAL_STATE                               0x40B4
#define VAR_TRICK_HOUSE_ENTER_FROM_CORRIDOR              0x40B5
#define VAR_TRICK_HOUSE_PUZZLE_7_STATE_2                 0x40B6 // Leftover from RS, never set
#define VAR_SLATEPORT_FAN_CLUB_STATE                     0x40B7
#define VAR_UNUSED_0x40B8                                0x40B8 // Unused Var
#define VAR_MT_PYRE_STATE                                0x40B9
#define VAR_NEW_MAUVILLE_STATE                           0x40BA
#define VAR_UNUSED_0x40BB                                0x40BB // Unused Var
#define VAR_BRAVO_TRAINER_BATTLE_TOWER_ON                0x40BC
#define VAR_JAGGED_PASS_ASH_WEATHER                      0x40BD
#define VAR_GLASS_WORKSHOP_STATE                         0x40BE
#define VAR_METEOR_FALLS_STATE                           0x40BF
#define VAR_SOOTOPOLIS_MYSTERY_EVENTS_STATE              0x40C0
#define VAR_TRICK_HOUSE_PRIZE_PICKUP                     0x40C1
#define VAR_PACIFIDLOG_TM_RECEIVED_DAY                   0x40C2
#define VAR_VICTORY_ROAD_1F_STATE                        0x40C3
#define VAR_FOSSIL_RESURRECTION_STATE                    0x40C4 // 复原化石的状态
                                                                // 0：没有要复原的化石
                                                                // 1：化石正在复原
                                                                // 2：化石已经完成复原
#define VAR_WHICH_FOSSIL_REVIVED                         0x40C5 // 要复原化石的种类
                                                                // 0：没给化石
                                                                // 1：贝壳化石(菊石兽)
                                                                // 2：甲壳化石(化石盔)
                                                                // 3：秘密琥珀(化石翼龙)
                                                                // 4：根状化石(触手百合)
                                                                // 5：爪子化石(太古羽虫)
                                                                // 6：头盖化石(头盖龙)
                                                                // 7：盾甲化石(盾甲龙)
                                                                // 8：背盖化石(原盖海龟)
                                                                // 9：羽毛化石(始祖小鸟)
                                                                // 10：颚之化石(宝宝暴龙)
                                                                // 11：鳍之化石(冰雪龙)
#define VAR_STEVENS_HOUSE_STATE                          0x40C6
#define VAR_OLDALE_RIVAL_STATE                           0x40C7
#define VAR_JAGGED_PASS_STATE                            0x40C8
#define VAR_SCOTT_PETALBURG_ENCOUNTER                    0x40C9
#define VAR_SKY_PILLAR_STATE                             0x40CA
#define VAR_MIRAGE_TOWER_STATE                           0x40CB
#define VAR_FOSSIL_MANIAC_STATE                          0x40CC
#define VAR_CABLE_CLUB_TUTORIAL_STATE                    0x40CD
#define VAR_FRONTIER_BATTLE_MODE                         0x40CE
#define VAR_FRONTIER_FACILITY                            0x40CF
#define VAR_HAS_ENTERED_BATTLE_FRONTIER                  0x40D0 // Var is used like a flag.
#define VAR_SCOTT_STATE                                  0x40D1
#define VAR_SLATEPORT_OUTSIDE_MUSEUM_STATE               0x40D2
#define VAR_DEX_UPGRADE_JOHTO_STARTER_STATE              0x40D3
#define VAR_SS_TIDAL_SCOTT_STATE                         0x40D4 // Always equal to FLAG_MET_SCOTT_ON_SS_TIDAL
#define VAR_ROAMER_POKEMON                               0x40D5 // 0 = Latias, 1 = Latios
#define VAR_TRAINER_HILL_IS_ACTIVE                       0x40D6
#define VAR_SKY_PILLAR_RAYQUAZA_CRY_DONE                 0x40D7
#define VAR_SOOTOPOLIS_WALLACE_STATE                     0x40D8
#define VAR_HAS_TALKED_TO_SEAFLOOR_CAVERN_ENTRANCE_GRUNT 0x40D9
#define VAR_REGISTER_BIRCH_STATE                         0x40DA
#define VAR_UNUSED_0x40DB                                0x40DB // Unused Var
#define VAR_UNUSED_0x40DC                                0x40DC // Unused Var
#define VAR_GIFT_PICHU_SLOT                              0x40DD
#define VAR_GIFT_UNUSED_1                                0x40DE // Var is written to, but never read
#define VAR_GIFT_UNUSED_2                                0x40DF // Var is written to, but never read
#define VAR_GIFT_UNUSED_3                                0x40E0 // Var is written to, but never read
#define VAR_GIFT_UNUSED_4                                0x40E1 // Var is written to, but never read
#define VAR_GIFT_UNUSED_5                                0x40E2 // Var is written to, but never read
#define VAR_GIFT_UNUSED_6                                0x40E3 // Var is written to, but never read
#define VAR_GIFT_UNUSED_7                                0x40E4 // var is written to, but never read
#define VAR_UNUSED_0x40E5                                0x40E5 // Unused Var
#define VAR_DAILY_SLOTS                                  0x40E6
#define VAR_DAILY_WILDS                                  0x40E7
#define VAR_DAILY_BLENDER                                0x40E8
#define VAR_DAILY_PLANTED_BERRIES                        0x40E9
#define VAR_DAILY_PICKED_BERRIES                         0x40EA
#define VAR_DAILY_ROULETTE                               0x40EB
#define VAR_SECRET_BASE_STEP_COUNTER                     0x40EC // Used by Secret Base TV programs
#define VAR_SECRET_BASE_LAST_ITEM_USED                   0x40ED // Used by Secret Base TV programs
#define VAR_SECRET_BASE_LOW_TV_FLAGS                     0x40EE // Used by Secret Base TV programs
#define VAR_SECRET_BASE_HIGH_TV_FLAGS                    0x40EF // Used by Secret Base TV programs
#define VAR_SECRET_BASE_IS_NOT_LOCAL                     0x40F0 // Set to TRUE while in another player's secret base.
#define VAR_DAILY_BP                                     0x40F1
#define VAR_WALLY_CALL_STEP_COUNTER                      0x40F2
#define VAR_SCOTT_FORTREE_CALL_STEP_COUNTER              0x40F3
#define VAR_ROXANNE_CALL_STEP_COUNTER                    0x40F4
#define VAR_SCOTT_BF_CALL_STEP_COUNTER                   0x40F5
#define VAR_RIVAL_RAYQUAZA_CALL_STEP_COUNTER             0x40F6
#define VAR_UNUSED_0x40F7                                0x40F7 // Unused Var
#define VAR_UNUSED_0x40F8                                0x40F8 // Unused Var
#define VAR_UNUSED_0x40F9                                0x40F9 // Unused Var
#define VAR_UNUSED_0x40FA                                0x40FA // Unused Var
#define VAR_UNUSED_0x40FB                                0x40FB // Unused Var
#define VAR_UNUSED_0x40FC                                0x40FC // Unused Var
#define VAR_UNUSED_0x40FD                                0x40FD // Unused Var
#define VAR_UNUSED_0x40FE                                0x40FE // Unused Var
#define VAR_UNUSED_0x40FF                                0x40FF // Unused Var

#define VARS_END                                         0x40FF
#define VARS_COUNT                                       (VARS_END - VARS_START + 1)

#define SPECIAL_VARS_START            0x8000
// special vars
// They are commonly used as parameters to commands, or return values from commands.
#define VAR_0x8000                    0x8000
#define VAR_0x8001                    0x8001
#define VAR_0x8002                    0x8002
#define VAR_0x8003                    0x8003
#define VAR_0x8004                    0x8004
#define VAR_0x8005                    0x8005
#define VAR_0x8006                    0x8006
#define VAR_0x8007                    0x8007
#define VAR_0x8008                    0x8008
#define VAR_0x8009                    0x8009
#define VAR_0x800A                    0x800A
#define VAR_0x800B                    0x800B
#define VAR_FACING                    0x800C
#define VAR_RESULT                    0x800D
#define VAR_ITEM_ID                   0x800E
#define VAR_LAST_TALKED               0x800F
#define VAR_CONTEST_RANK              0x8010
#define VAR_CONTEST_CATEGORY          0x8011
#define VAR_MON_BOX_ID                0x8012
#define VAR_MON_BOX_POS               0x8013
#define VAR_UNUSED_0x8014             0x8014
#define VAR_TRAINER_BATTLE_OPPONENT_A 0x8015 // Alias of gTrainerBattleOpponent_A

#define SPECIAL_VARS_END              0x8015

// If an overworld trigger uses this pseudo-variable as the trigger check,
// then the script will be run using RunScriptImmediately instead of in the
// global script context. This means it will run faster, but cannot do any
// cutscenes nor call a wait command. Used for weather effects in vanilla.
#define TRIGGER_RUN_IMMEDIATELY   0


// Expansion-only variable names appended after Project-DP.
#define NUM_TEMP_VARS              (TEMP_VARS_END - TEMP_VARS_START + 1)
#define VAR_WONDER_NEWS_STEP_COUNTER                     0x402E
#define VAR_UNUSED_0x404E                                0x404E // Unused Var
#define VAR_VERDANTURF_TOWN_STATE                        0x4055 // Unused Var
#define VAR_PACIFIDLOG_TOWN_STATE                        0x4056 // Unused Var
#define VAR_SLATEPORT_CITY_STATE                         0x4058
#define VAR_MAUVILLE_CITY_STATE                          0x4059 // Unused Var
#define VAR_TEMP_CHALLENGE_STATUS  VAR_TEMP_0
#define VAR_TEMP_MIXED_RECORDS         VAR_TEMP_0
#define VAR_TEMP_RECORD_MIX_GIFT_ITEM  VAR_TEMP_1
#define VAR_TEMP_PLAYING_PYRAMID_MUSIC  VAR_TEMP_E
#define VAR_TEMP_FRONTIER_TUTOR_SELECTION  VAR_TEMP_D
#define VAR_TEMP_FRONTIER_TUTOR_ID         VAR_TEMP_E
#define VAR_TEMP_TRANSFERRED_SPECIES  VAR_TEMP_1
#define TESTING_VARS_START                  0x9000
#define TESTING_VAR_DIFFICULTY              (TESTING_VARS_START + 0x0)
#define TESTING_VAR_TRAINER_SLIDES          (TESTING_VARS_START + 0x1)
#define TESTING_VAR_UNUSED_2                (TESTING_VARS_START + 0x2)
#define TESTING_VAR_UNUSED_3                (TESTING_VARS_START + 0x3)
#define TESTING_VAR_UNUSED_4                (TESTING_VARS_START + 0x4)
#define TESTING_VAR_UNUSED_5                (TESTING_VARS_START + 0x5)
#define TESTING_VAR_UNUSED_6                (TESTING_VARS_START + 0x6)
#define TESTING_VAR_UNUSED_7                (TESTING_VARS_START + 0x7)
#endif // GUARD_CONSTANTS_VARS_H
