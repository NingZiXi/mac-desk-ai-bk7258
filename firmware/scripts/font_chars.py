"""Characters of the UI fonts: ASCII, common punctuation, GB2312 level 1 (3755) and a hand-picked list."""
EXTRA = ("遛莓·×÷°—–‘’“”…、。〈〉《》「」『』【】〔〕！（），．：；？～％＋－＝／￥℃→←↑↓"
         "嗯哦噢哟喔呃嘿嗨嘻咯咦咧哒啵嘛唔噗噜嗷喵汪咪咕叽哎呦哇啾嘟嘀嗒囧萌奥妮娜莉莎薇婷琪瑶璐琳瑾瑜璇"
         "昊晗梓煜烨炜琦睿骏鑫淼焱皓轩浩哲翰霖彬馨怡嫣妍婕姝娅颖茜蕾芷萱芸茉蔷薇芙蓉玫瑰猕猴桃榴莲柠檬"
         "芒葡萄橙柚荔枝粥煲馄饨饺馒麻辣烫咖啡奶昔奢侈尴尬邂逅憧憬缱绻旖旎璀璨氤氲涟漪蜻蜓蝴蝶蜘蛛螃蟹"
         "蚂蚁蟑螂蝙蝠鹦鹉麒麟貔貅狮猩猿狐狸獭浣熊蜥蜴鲨鳄鳗鱿鲸鹭鸳鸯鹌鹑鹈鹕犸恐龙侏罗纪耶稣佛祖禅"
         "您俩仨咱她它祂甭孬忐忑淅沥琵琶笙箫唢呐瑟咚锵叮铛曦熹旭岚嶙峋崎岖蜿蜒潺湲汐泸沪渝粤闽赣皖浙"
         "鄂湘琼黔滇陕甘宁冀豫晋辽吉邯郸衢圳莞珲亳濮漯泗沭沂淄兖邳诩琅琊臧诸葛亮瑜懿戬哪吒妲妃嫦娥嬴"
         "痘疹癣痔瘩疙瘫痪癫痫癌肘膝踝髋颅腺胰肽氨酶嘌呤嘧啶烷烯炔羟醛酮酯苷钛钴镍锂硒锗砷溴氪氙铯铂")

chars = {chr(c) for c in range(0x20, 0x7F)} | set(EXTRA)
for hi in range(0xB0, 0xD8):
    for lo in range(0xA1, 0xFF):
        try:
            chars.add(bytes((hi, lo)).decode("gb2312"))
        except UnicodeDecodeError:
            pass
chars = sorted(chars, key=ord)
