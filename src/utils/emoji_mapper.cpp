#include "utils/emoji_mapper.h"
#include <unordered_map>

namespace spotcloud::utils {

namespace {

// Comprehensive NetEase Cloud Music emoticon dictionary
const std::unordered_map<std::wstring_view, std::wstring_view> kEmoticonMap = {
    // 1. Official 60-panel NetEase Emoticons (in panel order, top-to-bottom, left-to-right)
    { L"[大笑]", L"😃" },
    { L"[可爱]", L"😊" },
    { L"[憨笑]", L"☺️" },
    { L"[色]",   L"😍" },
    { L"[亲亲]", L"😘" },
    { L"[惊恐]", L"😱" },
    { L"[流泪]", L"😭" },
    { L"[亲]",   L"😚" },
    { L"[呆]",   L"😳" },
    { L"[哀伤]", L"😔" },
    { L"[呲牙]", L"😁" },
    { L"[吐舌]", L"😝" },
    { L"[撇嘴]", L"😒" },
    { L"[怒]",   L"😡" },
    { L"[奸笑]", L"😏" },
    { L"[汗]",   L"😓" },
    { L"[痛苦]", L"😣" },
    { L"[惶恐]", L"😰" },
    { L"[生病]", L"😨" },
    { L"[口罩]", L"😷" },
    { L"[大哭]", L"😂" },
    { L"[晕]",   L"😵" },
    { L"[发怒]", L"👿" },
    { L"[开心]", L"😄" },
    { L"[鬼脸]", L"😜" },
    { L"[皱眉]", L"🙁" },
    { L"[流感]", L"😢" },
    { L"[爱心]", L"❤️" },
    { L"[心碎]", L"💔" },
    { L"[钟情]", L"💘" },
    { L"[星星]", L"⭐" },
    { L"[生气]", L"💢" },
    { L"[便便]", L"💩" },
    { L"[强]",   L"👍" },
    { L"[弱]",   L"👎" },
    { L"[拜]",   L"🙏" },
    { L"[牵手]", L"👫" },
    { L"[跳舞]", L"👯" },
    { L"[禁止]", L"🙅" },
    { L"[这边]", L"💁" },
    { L"[爱意]", L"💏" },
    { L"[示爱]", L"💑" },
    { L"[嘴唇]", L"👄" },
    { L"[狗]",   L"🐶" },
    { L"[猫]",   L"🐱" },
    { L"[猪]",   L"🐷" },
    { L"[兔子]", L"🐰" },
    { L"[小鸡]", L"🐤" },
    { L"[公鸡]", L"🐔" },
    { L"[幽灵]", L"👻" },
    { L"[圣诞]", L"🎅" },
    { L"[外星]", L"👽" },
    { L"[钻石]", L"💎" },
    { L"[礼物]", L"🎁" },
    { L"[男孩]", L"👦" },
    { L"[女孩]", L"👧" },
    { L"[蛋糕]", L"🎂" },
    { L"[18]",   L"🔞" },
    { L"[圈]",   L"⭕" },
    { L"[叉]",   L"❌" },

    // 2. Additional common user shortcodes & aliases
    { L"[笑哭]", L"😂" },
    { L"[泪奔]", L"😭" },
    { L"[飞吻]", L"😘" },
    { L"[害羞]", L"😊" },
    { L"[调皮]", L"😜" },
    { L"[发呆]", L"😶" },
    { L"[惊呆]", L"😲" },
    { L"[偷笑]", L"🤭" },
    { L"[捂脸]", L"🤦" },
    { L"[机智]", L"🤓" },
    { L"[思考]", L"🤔" },
    { L"[难过]", L"😞" },
    { L"[悲伤]", L"😔" },
    { L"[白眼]", L"🙄" },
    { L"[傲慢]", L"😤" },
    { L"[愤怒]", L"😡" },
    { L"[流汗]", L"😅" },
    { L"[尴尬]", L"😅" },
    { L"[冷汗]", L"😰" },
    { L"[抓狂]", L"😫" },
    { L"[吐]",   L"🤮" },
    { L"[委屈]", L"🥺" },
    { L"[疑问]", L"❓" },
    { L"[嘘]",   L"🤫" },
    { L"[衰]",   L"😩" },
    { L"[敲打]", L"👊" },
    { L"[再见]", L"👋" },
    { L"[擦汗]", L"💧" },
    { L"[抠鼻]", L"🤥" },
    { L"[鼓掌]", L"👏" },
    { L"[糗大了]", L"🙈" },
    { L"[坏笑]", L"😏" },
    { L"[左哼哼]", L"😒" },
    { L"[右哼哼]", L"😏" },
    { L"[哈欠]", L"🥱" },
    { L"[困]",   L"🥱" },
    { L"[得意]", L"😎" },
    { L"[愉快]", L"😊" },
    { L"[微笑]", L"🙂" },
    { L"[狗头]", L"🐶" },
    { L"[猪头]", L"🐷" },
    { L"[鄙视]", L"👎" },
    { L"[差劲]", L"👎" },
    { L"[赞]",   L"👍" },
    { L"[胜利]", L"✌️" },
    { L"[抱拳]", L"🙏" },
    { L"[勾引]", L"👉" },
    { L"[拳头]", L"✊" },
    { L"[爱你]", L"🤟" },
    { L"[NO]",   L"🙅" },
    { L"[OK]",   L"👌" },
    { L"[抱抱]", L"🫂" },
    { L"[互粉]", L"🤝" },
    { L"[握手]", L"🤝" },
    { L"[玫瑰]", L"🌹" },
    { L"[凋谢]", L"🥀" },
    { L"[西瓜]", L"🍉" },
    { L"[啤酒]", L"🍺" },
    { L"[咖啡]", L"☕" },
    { L"[饭]",   L"🍚" },
    { L"[蜡烛]", L"🕯️" },
    { L"[炸弹]", L"💣" },
    { L"[刀]",   L"🔪" },
    { L"[音乐]", L"🎵" },
    { L"[太阳]", L"☀️" },
    { L"[月亮]", L"🌙" },
};

} // namespace

bool MightContainEmoticon(std::wstring_view text) noexcept {
    return text.find(L'[') != std::wstring_view::npos && text.find(L']') != std::wstring_view::npos;
}

std::wstring ReplaceNeteaseEmoticons(std::wstring_view text) {
    if (!MightContainEmoticon(text)) {
        return std::wstring(text);
    }

    std::wstring result;
    result.reserve(text.length());

    size_t i = 0;
    const size_t len = text.length();

    while (i < len) {
        if (text[i] == L'[') {
            size_t closePos = text.find(L']', i + 1);
            // Emoticon shortcodes are typically 1-6 characters between brackets, e.g. [可爱] or [糗大了]
            if (closePos != std::wstring_view::npos && (closePos - i) <= 8) {
                std::wstring_view tag = text.substr(i, closePos - i + 1);
                auto it = kEmoticonMap.find(tag);
                if (it != kEmoticonMap.end()) {
                    result.append(it->second);
                    i = closePos + 1;
                    continue;
                }
            }
        }
        result.push_back(text[i]);
        ++i;
    }

    return result;
}

} // namespace spotcloud::utils
