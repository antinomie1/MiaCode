namespace ValidationMessage {

const QString& kInvalidNotePrefix()
{
    static const QString value = QStringLiteral("Invalid note: ");
    return value;
}

const QString& kUnterminatedBpmBlock()
{
    static const QString value = QStringLiteral("Unterminated BPM block");
    return value;
}

const QString& kInvalidBpmValue()
{
    static const QString value = QStringLiteral("Invalid BPM value");
    return value;
}

const QString& kBpmMissingExplicitSubdivision()
{
    static const QString value = QStringLiteral("Note subdivision is unspecified");
    return value;
}

const QString& kUnterminatedBeatBlock()
{
    static const QString value = QStringLiteral("Unterminated beat block");
    return value;
}

const QString& kInvalidBeatValue()
{
    static const QString value = QStringLiteral("Invalid beat value");
    return value;
}

const QString& kInvalidBeatValueStrictPrefix()
{
    static const QString value = QStringLiteral("Invalid beat value for strict mode: ");
    return value;
}

const QString& kStrictDivisorSuffix()
{
    static const QString value = QStringLiteral(" (must be a positive divisor of 384)");
    return value;
}

const QString& kBeatValueAbove384Prefix()
{
    static const QString value = QStringLiteral("Beat value above 384 may cause transfer issues: ");
    return value;
}

const QString& kInvalidHsValue()
{
    static const QString value = QStringLiteral("Invalid <HS*N> value");
    return value;
}

const QString& kInvalidBreakSlideModifierPositionPrefix()
{
    static const QString value = QStringLiteral("Invalid break slide modifier position: ");
    return value;
}

const QString& kInvalidSlideDurationPlacementPrefix()
{
    static const QString value = QStringLiteral("Invalid slide duration placement: ");
    return value;
}

const QString& kInvalidSlideDurationPrefix()
{
    static const QString value = QStringLiteral("Invalid slide duration: ");
    return value;
}

const QString& kInvalidHoldDurationPrefix()
{
    static const QString value = QStringLiteral("Invalid hold duration: ");
    return value;
}

const QString& kInvalidHoldModifierSequencePrefix()
{
    static const QString value = QStringLiteral("Invalid hold modifier sequence: ");
    return value;
}

const QString& kNonCanonicalHoldModifierPlacementPrefix()
{
    static const QString value = QStringLiteral("Non-canonical hold modifier placement: ");
    return value;
}

const QString& kShortHoldMustEndWithHPrefix()
{
    static const QString value = QStringLiteral(
        "Short hold must end with 'h' for previewer compatibility: ");
    return value;
}

const QString& kInvalidTouchHoldDurationPrefix()
{
    static const QString value = QStringLiteral("Invalid touch-hold duration: ");
    return value;
}

const QString& kTouchDurationRequiresHPrefix()
{
    static const QString value = QStringLiteral("Touch duration requires 'h': ");
    return value;
}

const QString& kInvalidTouchTokenPrefix()
{
    static const QString value = QStringLiteral("Invalid touch token: ");
    return value;
}

const QString& kNonCanonicalCenterTouchPrefix()
{
    static const QString value = QStringLiteral("Non-canonical center touch token (use C): ");
    return value;
}

const QString& kMisplacedSlideHeadModifierPrefix()
{
    static const QString value = QStringLiteral(
        "Slide head modifier (?, !, @) may only appear between slide head and shape: ");
    return value;
}

const QString& kMisplacedTapStarModifierPrefix()
{
    static const QString value = QStringLiteral(
        "Tap-star modifier ($) may only appear within a tap: ");
    return value;
}

const QString& kInvalidSlideChainPrefix()
{
    static const QString value = QStringLiteral("Invalid slide chain syntax: ");
    return value;
}

const QString& kInvalidTouchModifierPrefix()
{
    static const QString value = QStringLiteral("Invalid touch modifier: ");
    return value;
}

const QString& kFullwidthDigitPrefix()
{
    static const QString value = QStringLiteral("Fullwidth digit detected, use halfwidth digits: ");
    return value;
}

const QString& kFullwidthTouchRegionPrefix()
{
    static const QString value = QStringLiteral("Fullwidth touch region letter detected, use halfwidth region letters: ");
    return value;
}

const QString& kFullwidthModifierPrefix()
{
    static const QString value = QStringLiteral("Fullwidth modifier detected, use halfwidth modifiers: ");
    return value;
}

const QString& kFullwidthBracketPrefix()
{
    static const QString value = QStringLiteral("Fullwidth bracket detected, use halfwidth brackets: ");
    return value;
}

const QString& kFullwidthSeparatorPrefix()
{
    static const QString value = QStringLiteral("Fullwidth separator detected, use halfwidth separators: ");
    return value;
}

const QString& kFullwidthSlideSymbolPrefix()
{
    static const QString value = QStringLiteral("Fullwidth slide symbol detected, use halfwidth slide symbols: ");
    return value;
}

const QString& kFullwidthLatinLetterPrefix()
{
    static const QString value = QStringLiteral("Fullwidth latin letter detected, use halfwidth letters: ");
    return value;
}

const QString& kMissingBeatSeparator()
{
    static const QString value = QStringLiteral("Missing beat separator ','");
    return value;
}

const QString& kLineEndNoteMissingComma()
{
    static const QString value = QStringLiteral("Line-end note is missing trailing ','");
    return value;
}

const QString& kMissingCommaBeforeDirectivePrefix()
{
    static const QString value = QStringLiteral("Missing ',' between note and directive: ");
    return value;
}

const QString& kInvalidSlideStarBranchPrefix()
{
    static const QString value = QStringLiteral("Invalid '*' slide branch (must omit the slide head): ");
    return value;
}

const QString& kEmptySlideStarBranchPrefix()
{
    static const QString value = QStringLiteral("Invalid empty '*' slide branch: ");
    return value;
}

const QString& kRepeatedSlashSeparator()
{
    static const QString value = QStringLiteral("Repeated separator '//' is not allowed");
    return value;
}

const QString& kSeparatorMissingOperand()
{
    static const QString value = QStringLiteral("Separator '/' or '`' is missing an adjacent note");
    return value;
}

const QString& kUnmatchedClosingBracketPrefix()
{
    static const QString value = QStringLiteral("Unmatched closing bracket '");
    return value;
}

const QString& kUnclosedBracketPrefix()
{
    static const QString value = QStringLiteral("Unclosed bracket '");
    return value;
}

const QString& kChartEmpty()
{
    static const QString value = QStringLiteral("Chart is empty.");
    return value;
}

const QString& kInvalidTerminalMarkerPrefix()
{
    static const QString value = QStringLiteral("Invalid terminal marker placement: ");
    return value;
}

QString formatInvalidNote(const QString& token)
{
    return QStringLiteral("%1%2").arg(kInvalidNotePrefix(), token);
}

QString formatStrictBeatValue(int beats)
{
    return QStringLiteral("%1%2%3")
        .arg(kInvalidBeatValueStrictPrefix())
        .arg(beats)
        .arg(kStrictDivisorSuffix());
}

QString formatBeatValueClamped(int beats)
{
    return QStringLiteral("%1%2").arg(kBeatValueAbove384Prefix(), QString::number(beats));
}

const QHash<QString, QString>& zhExactMap()
{
    static const QHash<QString, QString> map{
        {QStringLiteral("Expected A1-A8, B1-B8, C, D1-D8 or E1-E8 after X"), QStringLiteral("噪域 X 后须跟 A1–A8、B1–B8、C、D1–D8 或 E1–E8")},
        {QStringLiteral("Expected a non-negative Hold duration such as [8:1] or [#0.5]"), QStringLiteral("噪域时长须用非负的 Hold 时值，例如 [8:1] 或 [#0.5]")},
        {QStringLiteral("Invalid Alpha editor directive"), QStringLiteral("编辑标记无效，请检查拍号、颜色或音符流的起止位置")},
        {QStringLiteral("Place d once immediately after the lane"), QStringLiteral("D 区标记 d 只能写一次，紧跟键位数字")},
        {QStringLiteral("A star tap accepts one or two dollar signs"), QStringLiteral("星形 TAP 只能写一个或两个 $")},
        {QStringLiteral("Place m once on a slide endpoint with a duration"), QStringLiteral("滑条体的 m 只能写一次，放在带时长的终点后")},
        {QStringLiteral("A note head accepts only one m"), QStringLiteral("音符头的 Mine 标记 m 只能写一次")},
        {kInvalidBpmValue(), QStringLiteral("BPM 数值无效")},
        {QStringLiteral("Write f only once per note"), QStringLiteral("每个音符只能写一个烟花标记 f")},
        {QStringLiteral("Write each Touch modifier only once"), QStringLiteral("每个 Touch 修饰符只能写一次")},
        {QStringLiteral("Expected a lane from 1 to 8 after A, B, D or E"), QStringLiteral("A、B、D、E 区后须写 1 到 8 的位置编号")},
        {QStringLiteral("Place f on the slide head"), QStringLiteral("滑条的烟花标记 f 必须写在起点后，不能写在轨迹上")},
        {kBpmMissingExplicitSubdivision(), QStringLiteral("note未指定分音")},
        {kInvalidBeatValue(), QStringLiteral("分拍数值无效")},
        {kUnterminatedBpmBlock(), QStringLiteral("BPM 块未闭合")},
        {kUnterminatedBeatBlock(), QStringLiteral("分拍块未闭合")},
        {kInvalidHsValue(), QStringLiteral("<HS*N> 数值无效")},
        {kMissingBeatSeparator(), QStringLiteral("缺少拍间分隔符 ','")},
        {kRepeatedSlashSeparator(), QStringLiteral("不允许使用连续分隔符 '//'")},
        {kSeparatorMissingOperand(), QStringLiteral("分隔符 '/' 或 '`' 缺少相邻音符")},
        {kChartEmpty(), QStringLiteral("谱面为空。")},
    };
    return map;
}

const QHash<QString, QString>& zhPrefixMap()
{
    static const QHash<QString, QString> map{
        {kInvalidBreakSlideModifierPositionPrefix(), QStringLiteral("Break Slide 修饰符 b 位置可能导致转谱错误：")},
        {kInvalidSlideDurationPlacementPrefix(), QStringLiteral("Slide 时值块位置可能导致转谱错误：")},
        {kInvalidSlideDurationPrefix(), QStringLiteral("Slide 时值无效：")},
        {kInvalidHoldDurationPrefix(), QStringLiteral("Hold 时值无效：")},
        {kInvalidHoldModifierSequencePrefix(), QStringLiteral("Hold 修饰符顺序无效：")},
        {kNonCanonicalHoldModifierPlacementPrefix(), QStringLiteral("Hold 修饰符位置可能导致上机转换错误：")},
        {kShortHoldMustEndWithHPrefix(), QStringLiteral("为兼容部分预览器，短 Hold 必须以 'h' 结尾：")},
        {kInvalidTouchHoldDurationPrefix(), QStringLiteral("TouchHold 时值无效：")},
        {kTouchDurationRequiresHPrefix(), QStringLiteral("Touch 时值需要 'h' 修饰符：")},
        {kInvalidTouchTokenPrefix(), QStringLiteral("Touch 音符无效：")},
        {kNonCanonicalCenterTouchPrefix(), QStringLiteral("非典范的中心 Touch 音符（应使用 C）：")},
        {kInvalidTouchModifierPrefix(), QStringLiteral("Touch 修饰符无效：")},
        {kMisplacedSlideHeadModifierPrefix(), QStringLiteral("Slide head 修饰符（?、!、@）只能出现在 slide head 与 shape 之间：")},
        {kMisplacedTapStarModifierPrefix(), QStringLiteral("Tap-star 修饰符（$）只能出现在 tap 中：")},
        {kInvalidSlideChainPrefix(), QStringLiteral("Slide 段链语法无效：")},
        {kMissingCommaBeforeDirectivePrefix(), QStringLiteral("音符与指令（{} () <HS*>）之间缺少分隔符 ','：")},
        {kInvalidSlideStarBranchPrefix(), QStringLiteral("'*' 同头 Slide 分支语法无效（* 后必须省略 slide 头部，如 5q2[4:1]*p8[4:1]）：")},
        {kEmptySlideStarBranchPrefix(), QStringLiteral("'*' 同头 Slide 分支不能为空：")},
        {kFullwidthDigitPrefix(), QStringLiteral("检测到全角数字，请改用半角数字：")},
        {kFullwidthTouchRegionPrefix(), QStringLiteral("检测到全角触摸区域字母，请改用半角区域字母：")},
        {kFullwidthModifierPrefix(), QStringLiteral("检测到全角修饰符，请改用半角修饰符：")},
        {kFullwidthBracketPrefix(), QStringLiteral("检测到全角括号，请改用半角括号：")},
        {kFullwidthSeparatorPrefix(), QStringLiteral("检测到全角分隔符，请改用半角分隔符：")},
        {kFullwidthSlideSymbolPrefix(), QStringLiteral("检测到全角 Slide 符号，请改用半角符号：")},
        {kFullwidthLatinLetterPrefix(), QStringLiteral("检测到全角字母，请改用半角字母：")},
        {kInvalidTerminalMarkerPrefix(), QStringLiteral("终止标记 E 位置无效：")},
        {kInvalidNotePrefix(), QStringLiteral("音符无效：")},
        {kInvalidBeatValueStrictPrefix(), QStringLiteral("分拍数值可能导致转谱错误：")},
        {kBeatValueAbove384Prefix(), QStringLiteral("分拍数值大于 384，可能导致转谱错误：")},
        {kUnmatchedClosingBracketPrefix(), QStringLiteral("未匹配的右括号 '")},
        {kUnclosedBracketPrefix(), QStringLiteral("未闭合的左括号 '")},
    };
    return map;
}

const QHash<QString, QString>& jaExactMap()
{
    static const QHash<QString, QString> map{
        {QStringLiteral("Expected A1-A8, B1-B8, C, D1-D8 or E1-E8 after X"), QStringLiteral("ノイズ領域 X の後に A1–A8、B1–B8、C、D1–D8 または E1–E8 を指定してください")},
        {QStringLiteral("Expected a non-negative Hold duration such as [8:1] or [#0.5]"), QStringLiteral("ノイズ領域に 0 以上の Hold 長を指定してください（例 [8:1] または [#0.5]）")},
        {QStringLiteral("Invalid Alpha editor directive"), QStringLiteral("拍子、色またはノーツストリームの区切りが不正です")},
        {QStringLiteral("Place d once immediately after the lane"), QStringLiteral("D エリアの d はレーン番号の直後に 1 回だけ書いてください")},
        {QStringLiteral("A star tap accepts one or two dollar signs"), QStringLiteral("星形 TAP の $ は 1 個または 2 個です")},
        {QStringLiteral("Place m once on a slide endpoint with a duration"), QStringLiteral("スライド本体の m は長さを指定した終点の後に 1 回だけ書いてください")},
        {QStringLiteral("A note head accepts only one m"), QStringLiteral("始点の Mine 記号 m は 1 回だけ書いてください")},
        {kInvalidBpmValue(), QStringLiteral("BPM の値が無効です")},
        {QStringLiteral("Write f only once per note"), QStringLiteral("花火の f はノーツごとに 1 回だけ書いてください")},
        {QStringLiteral("Write each Touch modifier only once"), QStringLiteral("タッチの各修飾子は 1 回だけ指定してください")},
        {QStringLiteral("Expected a lane from 1 to 8 after A, B, D or E"), QStringLiteral("A、B、D、E エリアの後に 1～8 の番号を指定してください")},
        {QStringLiteral("Place f on the slide head"), QStringLiteral("花火の f はスライドの始点の直後に書いてください")},
        {kBpmMissingExplicitSubdivision(), QStringLiteral("ノートに分音が指定されていません")},
        {kInvalidBeatValue(), QStringLiteral("分音数の値が無効です")},
        {kUnterminatedBpmBlock(), QStringLiteral("BPM 括弧が閉じられていません")},
        {kUnterminatedBeatBlock(), QStringLiteral("分音括弧が閉じられていません")},
        {kInvalidHsValue(), QStringLiteral("<HS*N> の値が無効です")},
        {kMissingBeatSeparator(), QStringLiteral("拍区切りの ',' がありません")},
        {kRepeatedSlashSeparator(), QStringLiteral("連続する区切り記号 '//' は使えません")},
        {kSeparatorMissingOperand(), QStringLiteral("区切り記号 '/' または '`' の隣にノーツがありません")},
        {kChartEmpty(), QStringLiteral("譜面が空です。")},
    };
    return map;
}

const QHash<QString, QString>& jaPrefixMap()
{
    static const QHash<QString, QString> map{
        {kInvalidBreakSlideModifierPositionPrefix(), QStringLiteral("Break Slide の修飾子 b の位置により譜面変換でエラーになる可能性があります：")},
        {kInvalidSlideDurationPlacementPrefix(), QStringLiteral("Slide の音価ブロックの位置により譜面変換でエラーになる可能性があります：")},
        {kInvalidSlideDurationPrefix(), QStringLiteral("Slide の音価が無効です：")},
        {kInvalidHoldDurationPrefix(), QStringLiteral("Hold の音価が無効です：")},
        {kInvalidHoldModifierSequencePrefix(), QStringLiteral("Hold の修飾子の順序が無効です：")},
        {kNonCanonicalHoldModifierPlacementPrefix(), QStringLiteral("Hold の修飾子の位置により実機変換でエラーになる可能性があります：")},
        {kShortHoldMustEndWithHPrefix(), QStringLiteral("一部のプレビューアーとの互換性のため、短い Hold は 'h' で終える必要があります：")},
        {kInvalidTouchHoldDurationPrefix(), QStringLiteral("TouchHold の音価が無効です：")},
        {kTouchDurationRequiresHPrefix(), QStringLiteral("Touch の音価には 'h' 修飾子が必要です：")},
        {kInvalidTouchTokenPrefix(), QStringLiteral("Touch ノーツが無効です：")},
        {kNonCanonicalCenterTouchPrefix(), QStringLiteral("中央 Touch の非標準表記です（C を使ってください）：")},
        {kInvalidTouchModifierPrefix(), QStringLiteral("Touch の修飾子が無効です：")},
        {kMisplacedSlideHeadModifierPrefix(), QStringLiteral("Slide head 修飾子（?、!、@）は slide head と shape の間にのみ置けます：")},
        {kMisplacedTapStarModifierPrefix(), QStringLiteral("Tap-star 修飾子（$）は tap にのみ置けます：")},
        {kInvalidSlideChainPrefix(), QStringLiteral("Slide チェーンの構文が無効です：")},
        {kMissingCommaBeforeDirectivePrefix(), QStringLiteral("ノーツと指令（{} () <HS*>）の間に区切りの ',' がありません：")},
        {kInvalidSlideStarBranchPrefix(), QStringLiteral("'*' による同一始点 Slide 分岐の構文が無効です（* の後は slide 頭部を省略します。例：5q2[4:1]*p8[4:1]）：")},
        {kEmptySlideStarBranchPrefix(), QStringLiteral("'*' による同一始点 Slide 分岐を空にはできません：")},
        {kFullwidthDigitPrefix(), QStringLiteral("全角数字が見つかりました。半角数字を使ってください：")},
        {kFullwidthTouchRegionPrefix(), QStringLiteral("全角のタッチ領域文字が見つかりました。半角文字を使ってください：")},
        {kFullwidthModifierPrefix(), QStringLiteral("全角の修飾子が見つかりました。半角を使ってください：")},
        {kFullwidthBracketPrefix(), QStringLiteral("全角括弧が見つかりました。半角括弧を使ってください：")},
        {kFullwidthSeparatorPrefix(), QStringLiteral("全角の区切り記号が見つかりました。半角を使ってください：")},
        {kFullwidthSlideSymbolPrefix(), QStringLiteral("全角の Slide 記号が見つかりました。半角を使ってください：")},
        {kFullwidthLatinLetterPrefix(), QStringLiteral("全角の英字が見つかりました。半角を使ってください：")},
        {kInvalidTerminalMarkerPrefix(), QStringLiteral("終端マーカー E の位置が無効です：")},
        {kInvalidNotePrefix(), QStringLiteral("ノーツが無効です：")},
        {kInvalidBeatValueStrictPrefix(), QStringLiteral("分音数の値により譜面変換でエラーになる可能性があります：")},
        {kBeatValueAbove384Prefix(), QStringLiteral("分音数が 384 を超えています。譜面変換でエラーになる可能性があります：")},
        {kUnmatchedClosingBracketPrefix(), QStringLiteral("対応していない閉じ括弧 '")},
        {kUnclosedBracketPrefix(), QStringLiteral("閉じられていない開き括弧 '")},
    };
    return map;
}

const QVector<QString>& zhPrefixOrder()
{
    static const QVector<QString> order{
        kInvalidBeatValueStrictPrefix(),
        kBeatValueAbove384Prefix(),
        kInvalidBreakSlideModifierPositionPrefix(),
        kInvalidSlideDurationPlacementPrefix(),
        kInvalidSlideDurationPrefix(),
        kInvalidHoldDurationPrefix(),
        kInvalidHoldModifierSequencePrefix(),
        kNonCanonicalHoldModifierPlacementPrefix(),
        kShortHoldMustEndWithHPrefix(),
        kInvalidTouchHoldDurationPrefix(),
        kTouchDurationRequiresHPrefix(),
        kInvalidTouchTokenPrefix(),
        kNonCanonicalCenterTouchPrefix(),
        kInvalidTouchModifierPrefix(),
        kMisplacedSlideHeadModifierPrefix(),
        kMisplacedTapStarModifierPrefix(),
        kInvalidSlideChainPrefix(),
        kMissingCommaBeforeDirectivePrefix(),
        kInvalidSlideStarBranchPrefix(),
        kEmptySlideStarBranchPrefix(),
        kFullwidthDigitPrefix(),
        kFullwidthTouchRegionPrefix(),
        kFullwidthModifierPrefix(),
        kFullwidthBracketPrefix(),
        kFullwidthSeparatorPrefix(),
        kFullwidthSlideSymbolPrefix(),
        kFullwidthLatinLetterPrefix(),
        kInvalidTerminalMarkerPrefix(),
        kInvalidNotePrefix(),
        kUnmatchedClosingBracketPrefix(),
        kUnclosedBracketPrefix(),
    };
    return order;
}

QString detectShortHoldCompatibilityWarning(const QString& token)
{
    if (token.size() < 3
        || !isDigitLane(token.at(0))
        || token.contains(QChar('['))
        || token.endsWith(QChar('h'), Qt::CaseInsensitive)) {
        return {};
    }
    const QString modifiers = token.mid(1);
    if (!modifiers.contains(QChar('h'), Qt::CaseInsensitive)) {
        return {};
    }
    TapModifierState modifierState;
    if (!parseTapModifierSequence(modifiers, QString(), &modifierState) || !modifierState.hasHold) {
        return {};
    }
    return ValidationMessage::kShortHoldMustEndWithHPrefix() + token;
}

}  // namespace ValidationMessage

void clearPendingExplicitSubdivision(ParseState* state)
{
    if (state == nullptr) {
        return;
    }
    state->awaitingExplicitSubdivision = false;
}

void warnMissingExplicitSubdivision(ParseState* state)
{
    if (state == nullptr || !state->strictMode || !state->awaitingExplicitSubdivision) {
        return;
    }
    appendTokenWarning(
        state,
        state->awaitingSubdivisionLine,
        state->awaitingSubdivisionStartCol,
        ValidationMessage::kBpmMissingExplicitSubdivision(),
        state->awaitingSubdivisionEndCol
    );
    clearPendingExplicitSubdivision(state);
}

void recordPendingExplicitSubdivision(ParseState* state, int line, int startCol, int endCol)
{
    if (state == nullptr || !state->strictMode) {
        return;
    }
    state->awaitingExplicitSubdivision = true;
    state->awaitingSubdivisionLine = qMax(1, line);
    state->awaitingSubdivisionStartCol = qMax(1, startCol);
    state->awaitingSubdivisionEndCol = qMax(state->awaitingSubdivisionStartCol, endCol);
}

// Strict-only check. Returns the validation message to emit, or empty
// string if the token has no `?`, `!`, `@` (or all of them are validly
// placed in the slide-head region between the lane digit and the first
// slide-shape character).
QString detectMisplacedSlideHeadModifierMessage(const QString& token)
{
    bool hasSlideHeadCh = false;
    for (QChar ch : token) {
        miacode::task::CancellationScope::checkpoint();
        if (ch == QChar('?') || ch == QChar('!') || ch == QChar('@')) {
            hasSlideHeadCh = true;
            break;
        }
    }
    if (!hasSlideHeadCh) {
        return QString();
    }

    // The token must contain a slide-shape character to be a slide. If
    // there is no shape character, `?`/`!`/`@` cannot be valid head
    // modifiers — they are slide-only. Examples that hit this branch:
    // `1!`, `1h@`, `A1?`.
    int firstShapeIdx = -1;
    for (int i = 1; i < token.size(); ++i) {
        miacode::task::CancellationScope::checkpoint();
        if (isSlideShapeChar(token.at(i))) {
            firstShapeIdx = i;
            break;
        }
    }
    if (firstShapeIdx < 0) {
        return ValidationMessage::kMisplacedSlideHeadModifierPrefix() + token;
    }

    // Each `?`/`!`/`@` must sit at index in [1, firstShapeIdx). Order
    // relative to other head modifiers (`b`, `x`) is unrestricted —
    // parseSlideHeadModifierPrefix already accepts arbitrary
    // interleavings within the head region.
    for (int i = 0; i < token.size(); ++i) {
        miacode::task::CancellationScope::checkpoint();
        const QChar ch = token.at(i);
        if (ch != QChar('?') && ch != QChar('!') && ch != QChar('@')) {
            continue;
        }
        if (i < 1 || i >= firstShapeIdx) {
            return ValidationMessage::kMisplacedSlideHeadModifierPrefix() + token;
        }
    }
    return QString();
}

// Strict-only check. Returns the validation message to emit, or empty
// string if the token has no `$` (or the `$` sits in a pure-tap context).
// "Pure tap" = lane-digit-led, no slide-shape character, no `[…]`
// duration block, no `h` modifier (case-insensitive). `$` may be freely
// combined with `b` / `x` in either order — the parser already accepts
// that combination.
QString detectMisplacedTapStarModifierMessage(const QString& token)
{
    if (!token.contains(QChar('$'))) {
        return QString();
    }
    if (token.isEmpty() || !isDigitLane(token.at(0))) {
        return ValidationMessage::kMisplacedTapStarModifierPrefix() + token;
    }
    if (tokenContainsSlideShape(token)) {
        return ValidationMessage::kMisplacedTapStarModifierPrefix() + token;
    }
    if (token.contains(QChar('['))) {
        return ValidationMessage::kMisplacedTapStarModifierPrefix() + token;
    }
    if (token.contains(QChar('h'), Qt::CaseInsensitive)) {
        return ValidationMessage::kMisplacedTapStarModifierPrefix() + token;
    }
    return QString();
}

void parseAlphaSlide(ParseState* state, const QString& token, int line, int column, QVector<int>* group)
{
    const auto branches = QStringView(token).split(u'*');
    const int length = token.startsWith(u'C') ? 1
        : (isDigitLane(token.front()) && token.mid(1, 1) != u"d" ? 1 : 2);
    const QString head = token.left(length);
    for (int i = 0; i < branches.size(); ++i) {
        const int offset = branches.at(i).data() - token.constData();
        if (branches.at(i).isEmpty()) {
            appendTokenError(state, line, column + qMax(0, offset - 1),
                             ValidationMessage::kEmptySlideStarBranchPrefix() + token);
            continue;
        }
        const QString body = (i == 0 ? QString() : head) + branches.at(i);
        auto path = miacode::alpha::parseExtendedSlide(
            body, state->second, state->bpm, parseSlideWaitAndDuration, populateSlideFromLookup);
        if (!path.error.isEmpty()) {
            const int start = column + offset + qMax(0, path.offset - (i ? length : 0));
            appendTokenError(state, line, start, path.error, start + path.length - 1);
            continue;
        }
        const auto append = [&](TimelineNoteMarker& marker) {
            marker.sourceLine = line;
            marker.sourceCol = column;
            appendNote(state, marker, group);
        };
        if (i > 0) path.slide.hasHeadStar = false;
        else if (path.touchHead) append(*path.touchHead);
        append(path.slide);
    }
}

void parseNoiseZone(ParseState* state, const QString& token, int line, int column)
{
    const int bracket = token.indexOf(u'[');
    const int end = bracket < 0 ? int(token.size()) : bracket;
    const QString pad = token.mid(1, end - 1).toUpper();
    if (pad != u"C" && (pad.size() != 2 || !QStringView(u"ABDE").contains(pad.front())
                         || !isDigitLane(pad.back()))) {
        int valid = 1;
        if (!pad.isEmpty() && QStringView(u"ABCDE").contains(pad.front())) {
            ++valid;
            if (pad.front() != u'C' && pad.size() >= 2 && isDigitLane(pad.at(1))) ++valid;
        }
        const int bad = column + qMin(valid, end - 1);
        appendTokenError(state, line, bad, QStringLiteral("Expected A1-A8, B1-B8, C, D1-D8 or E1-E8 after X"),
                         qMax(bad, column + end - 1));
        return;
    }

    // An omitted length lasts one judgment frame. An explicit zero still
    // produces the warning, but has no active interval.
    double duration = 1.0 / 60.0;
    if (bracket >= 0) {
        const auto length = token.mid(bracket + 1, token.size() - bracket - 2);
        bool ok = false;
        if (token.endsWith(u']'))
            duration = parseHoldDurationSignature(length, state->bpm, &ok);
        if (!ok || !std::isfinite(duration) || duration < 0) {
            appendTokenError(state, line, column + bracket,
                QStringLiteral("Expected a non-negative Hold duration such as [8:1] or [#0.5]"),
                column + token.size() - 1);
            return;
        }
    }

    TimelineNoteMarker marker;
    marker.type = QStringLiteral("noise");
    marker.lane = marker.endLane = 9;
    marker.second = state->second;
    marker.endSecond = state->second + duration;
    marker.touchPad = pad;
    marker.touchPoint = touchPointForToken(pad);
    marker.sourceLine = line;
    marker.sourceCol = column;
    marker.fakeHead = marker.fakeTrack = true;
    appendNote(state, marker, nullptr);
}

void parseToken(ParseState* state, const QString& token, int lineNumber, int column, QVector<int>* groupIndices)
{
    if (state == nullptr) {
        return;
    }
    if (token.isEmpty()) {
        return;
    }

    // Image paths can contain m, f, full-width punctuation and slashes.
    // Parse annotations before checking modifier runs on the base token.
    if (token.startsWith(u'X')) {
        parseNoiseZone(state, token, lineNumber, column);
        return;
    }
    if (token.contains(u"~[")) {
        const auto inheritance = miacode::alpha::parseInheritance(token, state->second, state->bpm,
                                                                  parseSlideWaitAndDuration);
        if (!inheritance.error.isEmpty()) {
            const int start = column + inheritance.offset;
            appendTokenError(state, lineNumber, start, inheritance.error, start + inheritance.length - 1);
            return;
        }
        const int first = state->result.noteMarkers.size();
        const int errors = state->result.errors.size();
        const int warnings = state->result.warnings.size();
        parseToken(state, inheritance.baseToken, lineNumber, column, groupIndices);
        // Base parsing sees only the note. Translate any diagnostics back
        // across the removed annotations in the original UTF-16 source.
        const auto restoreColumns = [&](QVector<SimaiMessage>& messages, int begin) {
            for (int i = begin; i < messages.size(); ++i) {
                auto& message = messages[i];
                message.col = column + inheritance.sourceOffset(message.col - column);
                message.endCol = column + inheritance.sourceOffset(message.endCol - column);
            }
        };
        restoreColumns(state->result.errors, errors);
        restoreColumns(state->result.warnings, warnings);
        int branch = 0;
        for (int i = first; i < state->result.noteMarkers.size(); ++i) {
            auto& marker = state->result.noteMarkers[i];
            miacode::alpha::applyInheritance(marker, inheritance, branch);
            if (marker.type == u"slide" || marker.type == u"wifi") ++branch;
            state->result.durationSeconds = qMax(state->result.durationSeconds, marker.endSecond);
        }
        return;
    }

    if (const QString fullwidthIssue = detectFullwidthSyntaxIssueMessage(token); !fullwidthIssue.isEmpty()) {
        appendTokenError(state, lineNumber, column, fullwidthIssue, column + token.size() - 1);
        return;
    }

    if (miacode::alpha::isExtendedSlide(token)) {
        parseAlphaSlide(state, token, lineNumber, column, groupIndices);
        return;
    }

    if (const int first = token.indexOf(u'm'); first >= 0) {
        for (int i = first + 1; i < token.size() && !isSlideShapeChar(token.at(i)); ++i) {
            if (token.at(i) == u'm' && !tokenContainsSlideShape(token.left(first))) {
                appendTokenError(state, lineNumber, column + i, QStringLiteral("A note head accepts only one m"));
                return;
            }
        }
    }

    if (token.contains(u'f')) {
        bool inPath = false;
        bool firework = false;
        int depth = 0;
        for (int i = 1; i < token.size(); ++i) {
            const auto ch = token.at(i);
            if (ch == u'[') ++depth;
            else if (ch == u']') --depth;
            else if (!depth && isSlideShapeChar(ch)) inPath = true;
            else if (!depth && ch == u'f') {
                if (inPath || firework) {
                    appendTokenError(state, lineNumber, column + i, inPath
                        ? QStringLiteral("Place f on the slide head") : QStringLiteral("Write f only once per note"));
                    return;
                }
                firework = true;
            }
        }
    }

    // Strict-only character-placement checks. Emit before dispatching so
    // the user gets the specific diagnostic even when the downstream
    // parser would also reject the token with a more generic message.
    // Lenient mode is unchanged — these checks are gated on strictMode.
    if (state->strictMode) {
        if (const QString msg = detectMisplacedSlideHeadModifierMessage(token); !msg.isEmpty()) {
            appendTokenError(state, lineNumber, column, msg, column + token.size() - 1);
        }
        if (const QString msg = detectMisplacedTapStarModifierMessage(token); !msg.isEmpty()) {
            appendTokenError(state, lineNumber, column + token.indexOf(u'$'), msg);
            return;
        }
        if (const QString msg = ValidationMessage::detectShortHoldCompatibilityWarning(token); !msg.isEmpty()) {
            appendTokenWarning(state, lineNumber, column, msg, column + token.size() - 1);
        }
    }

    bool simpleDigitCluster = true;
    for (QChar ch : token) {
        miacode::task::CancellationScope::checkpoint();
        if (!isDigitLane(ch)) {
            simpleDigitCluster = false;
            break;
        }
    }
    if (simpleDigitCluster && token.size() > 1) {
        for (int i = 0; i < token.size(); ++i) {
            miacode::task::CancellationScope::checkpoint();
            parseTapOrHoldToken(state, token.mid(i, 1), lineNumber, column + i, groupIndices);
        }
        return;
    }

    if (isTouchPrefix(token)) {
        parseTouchToken(state, token, lineNumber, column, groupIndices);
        return;
    }
    if (token != u"E" && QStringView(u"ABDE").contains(token.front())) {
        appendTokenError(state, lineNumber, column + (token.size() > 1 ? 1 : 0),
                         QStringLiteral("Expected a lane from 1 to 8 after A, B, D or E"));
        return;
    }
    if (isDigitLane(token.at(0))) {
        parseTapOrHoldToken(state, token, lineNumber, column, groupIndices);
        return;
    }

    appendTokenError(state, lineNumber, column, classifyInvalidNoteMessage(token));
}

bool isTerminalMarkerText(QString text)
{
    text = text.trimmed();
    return text.compare(QStringLiteral("E"), Qt::CaseInsensitive) == 0;
}

bool lineTailIsTerminalMarker(const QString& line, int startIndex)
{
    if (startIndex < 0 || startIndex >= line.size()) {
        return false;
    }
    QString tail = line.mid(startIndex);
    const int commentIndex = tail.indexOf(QStringLiteral("||"));
    if (commentIndex >= 0) {
        tail = tail.left(commentIndex);
    }
    return isTerminalMarkerText(tail);
}

void applyInitialTimingMetadata(
    ParseState* state,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    if (state == nullptr) {
        return;
    }
    state->meterNumerator = timingMetadata.wholeTimeSignatureValid
        ? timingMetadata.wholeTimeSignatureNumerator
        : kDefaultMeterNumerator;
    state->meterDenominator = timingMetadata.wholeTimeSignatureValid
        ? timingMetadata.wholeTimeSignatureDenominator
        : kDefaultMeterDenominator;
}

struct TimedMarkerRef {
    int markerIndex = -1;
    double second = 0.0;
};

struct TouchWindowBuckets {
    QVector<TimedMarkerRef> slideHead;
    QVector<TimedMarkerRef> wifiHead;
    QVector<TimedMarkerRef> padEnter;
};

void sortTimedMarkerRefs(QVector<TimedMarkerRef>* refs)
{
    if (refs == nullptr || refs->size() < 2) {
        return;
    }
    std::sort(refs->begin(), refs->end(), [](const TimedMarkerRef& a, const TimedMarkerRef& b) {
        miacode::task::CancellationScope::checkpoint();
        if (a.second != b.second) {
            return a.second < b.second;
        }
        return a.markerIndex < b.markerIndex;
    });
}

template<typename MarkFn>
void markOpenIntervalMatches(
    const QVector<TimedMarkerRef>& centers,
    const QVector<TimedMarkerRef>& queries,
    double lowerRadius,
    double upperRadius,
    MarkFn&& markFn,
    bool excludeSelf = false)
{
    if (centers.isEmpty() || queries.isEmpty()) {
        return;
    }

    int left = 0;
    int right = 0;
    const int centerCount = centers.size();
    for (const TimedMarkerRef& query : queries) {
        miacode::task::CancellationScope::checkpoint();
        const double lowerBound = query.second - lowerRadius;
        const double upperBound = query.second + upperRadius;

        while (left < centerCount && !(centers[left].second > lowerBound)) {
            miacode::task::CancellationScope::checkpoint();
            ++left;
        }
        if (right < left) {
            right = left;
        }
        while (right < centerCount && centers[right].second < upperBound) {
            miacode::task::CancellationScope::checkpoint();
            ++right;
        }

        const int matchCount = right - left;
        if (matchCount <= 0) {
            continue;
        }
        if (excludeSelf && matchCount == 1 && centers[left].markerIndex == query.markerIndex) {
            continue;
        }
        markFn(query.markerIndex);
    }
}

SimaiParseResult parseInternal(
    const QString& sourceText,
    bool strictMode,
    const miacode::simai::SimaiTimingMetadata& timingMetadata,
    double startSecond = 0.0,
    double startBpm = kDefaultBpm,
    int stream = 0,
    QVector<SimaiAuthoringSlot>* authoring = nullptr,
    int sourceBase = 0,
    int contentStart = 0)
{
    const auto source = miacode::alpha::scanSource(sourceText);
    const QString& text = source.mainText;
    int regionIndex = 0;
    // A click belongs to the first each subgroup. Keep backtick boundaries
    // intact even on legacy charts that currently play all members together.
    const bool stagger = authoring || stream != 0 || miacode::alpha::usesStaggeredNotes(sourceText);
    double staggerSeconds = 0.0;
    int streamCount = 0;
    ParseState state;
    state.second = startSecond;
    state.bpm = startBpm;
    state.currentMeasureStartSecond = startSecond;
    state.strictMode = strictMode;
    applyInitialTimingMetadata(&state, timingMetadata);

    QString token;
    int tokenColumn = 1;
    QVector<int> currentGroup;
    // Strict-mode tracking for the each-group separators '/' and '`': a divider
    // must have a note on each side. eachOperandPending is true once a note has
    // been read on the separator's left; pendingSeparatorCol holds the column of
    // a '/' or '`' still awaiting a note on its right (-1 = none pending).
    bool eachOperandPending = false;
    int pendingSeparatorCol = -1;
    bool initializedMeasureLines = false;
    // Strict-mode tracking for directives ({beats}, (bpm), <HS*N>) that directly
    // follow a note with no ',' in between — usually a forgotten beat separator
    // (e.g. "{16} 1,1,1,1,1\n{16},,,"). True once a note character has been read
    // since the last ','; deliberately survives whitespace and line breaks
    // because neither is a beat separator.
    bool noteSinceComma = false;
    int pendingLineEndNoteCol = -1;
    int pendingLineEndNoteEndCol = -1;
    bool lineSawComma = false;

    const auto clearPendingLineEndNote = [&]() {
        pendingLineEndNoteCol = -1;
        pendingLineEndNoteEndCol = -1;
    };

    // Visual editing needs exactly the same clock, stream nesting, quoting and
    // source offsets as playback, but no slide geometry or judgment analysis.
    SimaiAuthoringSlot slot;
    slot.start = sourceBase + contentStart;
    int lineBase = sourceBase;
    int trailingComment = -1;
    bool incompleteSlot = false;
    const auto captureSlot = [&](int end, bool terminated) {
        slot.end = sourceBase + end;
        slot.second = state.second;
        slot.stream = stream;
        slot.terminated = terminated;
        if (!incompleteSlot) {
            slot.notePosition = !slot.items.isEmpty() ? slot.items.first().start
                : trailingComment >= 0 ? trailingComment : slot.end;
        }
        authoring->append(std::move(slot));
        slot = {};
        slot.start = sourceBase + end + 1;
        incompleteSlot = false;
        trailingComment = -1;
    };

    const auto flushToken = [&](int lineNumber) {
        if (token.isEmpty()) {
            return;
        }
        if (authoring) {
            incompleteSlot |= token == u"<" || token.count(u'[') != token.count(u']');
            slot.items.append({lineBase + tokenColumn - 1, int(token.size()), staggerSeconds > 0});
            token.clear();
            return;
        }
        const int parsedTokenColumn = tokenColumn;
        const int parsedTokenEndCol = tokenColumn + token.size() - 1;
        const int noteCountBefore = state.result.noteMarkers.size();
        const double slotSecond = state.second;
        if (staggerSeconds > 0) state.second += staggerSeconds;
        parseToken(&state, token, lineNumber, tokenColumn, &currentGroup);
        state.second = slotSecond;
        if (state.result.noteMarkers.size() > noteCountBefore) {
            warnMissingExplicitSubdivision(&state);
            pendingLineEndNoteCol = parsedTokenColumn;
            pendingLineEndNoteEndCol = parsedTokenEndCol;
        }
        token.clear();
    };
    const auto warnDirectiveAfterNote = [&](int lineNumber, const QString& line, int openIndex, int closeIndex) {
        if (!strictMode || !noteSinceComma) {
            return;
        }
        const int warningCol = pendingLineEndNoteCol >= 0 ? pendingLineEndNoteCol : openIndex + 1;
        const int warningEndCol = pendingLineEndNoteEndCol >= 0 ? pendingLineEndNoteEndCol : closeIndex + 1;
        appendTokenWarning(
            &state,
            lineNumber,
            warningCol,
            ValidationMessage::kMissingCommaBeforeDirectivePrefix()
                + line.mid(openIndex, closeIndex - openIndex + 1),
            warningEndCol
        );
        // One warning per forgotten ',' — a directive run like "1{16}(120)"
        // is a single missing separator, not two.
        noteSinceComma = false;
        clearPendingLineEndNote();
    };
    const auto advanceMeasureLinesTo = [&](double targetSecond) {
        const double measureDuration = measureDurationSeconds(
            state.bpm,
            state.meterNumerator,
            state.meterDenominator);
        if (miacode::alpha::skipDenseMeasures(state.currentMeasureStartSecond, targetSecond,
                                                measureDuration, kTimelineEpsilon)) return;
        while (state.currentMeasureStartSecond + measureDuration <= targetSecond + kTimelineEpsilon) {
            if (state.currentMeasureStartSecond + measureDuration <= state.currentMeasureStartSecond) break;
            miacode::task::CancellationScope::checkpoint();
            state.currentMeasureStartSecond += measureDuration;
            appendDistinctSecond(&state.result.measureLineSeconds, state.currentMeasureStartSecond);
        }
    };

    // Commands are blanked for the independent bracket check. Keep source
    // offsets unchanged, including newlines and UTF-16 columns inside TEXT.
    QStringList lines = text.split('\n');
    const auto nextSignificantLineDirectiveText = [&](int nextLineIndex) {
        for (int i = nextLineIndex; i < lines.size(); ++i) {
            miacode::task::CancellationScope::checkpoint();
            QString nextLine = lines.at(i);
            if (nextLine.endsWith('\r')) {
                nextLine.chop(1);
            }
            const QString trimmed = nextLine.trimmed();
            if (trimmed.isEmpty() || trimmed.startsWith(QStringLiteral("||"))) {
                continue;
            }
            if (trimmed.startsWith(QChar('('))) {
                const int close = trimmed.indexOf(QChar(')'), 1);
                return close >= 0 ? trimmed.left(close + 1) : QString();
            }
            if (trimmed.startsWith(QChar('{'))) {
                const int close = trimmed.indexOf(QChar('}'), 1);
                return close >= 0 ? trimmed.left(close + 1) : QString();
            }
            if (miacode::alpha::startsCommand(trimmed, 0)) {
                const int close = miacode::alpha::commandEnd(trimmed, 0);
                return close >= 0 ? trimmed.left(close + 1) : QString();
            }
            return QString();
        }
        return QString();
    };
    const auto warnLineEndNoteMissingComma = [&](int lineNumber, int nextLineIndex) {
        if (!strictMode
            || !lineSawComma
            || pendingLineEndNoteCol < 0) {
            return;
        }
        const QString nextDirective = nextSignificantLineDirectiveText(nextLineIndex);
        const QString message = nextDirective.isEmpty()
            ? ValidationMessage::kLineEndNoteMissingComma()
            : ValidationMessage::kMissingCommaBeforeDirectivePrefix() + nextDirective;
        appendTokenWarning(
            &state,
            lineNumber,
            pendingLineEndNoteCol,
            message,
            pendingLineEndNoteEndCol
        );
        noteSinceComma = false;
        clearPendingLineEndNote();
    };
    int nextLineStart = 0;
    int commandUntil = 0;
    bool slotHasNote = false;
    for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        miacode::task::CancellationScope::checkpoint();
        const int lineStart = nextLineStart;
        lineBase = sourceBase + lineStart;
        nextLineStart += lines.at(lineIndex).size() + 1;
        if (lineStart < commandUntil) {
            auto& continuation = lines[lineIndex];
            std::fill_n(continuation.begin(), qMin(commandUntil - lineStart, continuation.size()), u' ');
        }
        QString line = lines.at(lineIndex);
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        const int lineNumber = lineIndex + 1;
        // An overlay line starts at its own stream clock. These anchors
        // only navigate the editor, never the main waveform or metronome.
        if (!authoring && stream && lineIndex > 0)
            state.result.streamBeats.append({state.second, false, lineNumber, 1});
        // Each-groups never span a line break, so a separator's operands are
        // scoped to the current line.
        eachOperandPending = false;
        pendingSeparatorCol = -1;
        clearPendingLineEndNote();
        lineSawComma = false;
        if (!authoring && isTerminalMarkerText(line) && source.regions.isEmpty()) {
            warnMissingExplicitSubdivision(&state);
            continue;
        }
        if (!initializedMeasureLines) {
            appendDistinctSecond(&state.result.measureLineSeconds, state.currentMeasureStartSecond);
            initializedMeasureLines = true;
        }
        for (int i = 0; i < line.size(); ++i) {
            miacode::task::CancellationScope::checkpoint();
            const QChar ch = line.at(i);

            const int position = lineStart + i;
            while (regionIndex < source.regions.size() && source.regions.at(regionIndex).start < position)
                ++regionIndex;
            if (regionIndex < source.regions.size() && source.regions.at(regionIndex).start == position) {
                const auto& region = source.regions.at(regionIndex++);
                using miacode::alpha::RegionKind;
                if (authoring) {
                    flushToken(lineNumber);
                    // An incomplete block or a standalone @ directive at EOF
                    // has no safe insertion point on this line.
                    incompleteSlot |= region.kind == RegionKind::Invalid
                        || (region.end == text.size() && region.kind != RegionKind::Meter
                            && !(region.kind == RegionKind::Stream && sourceText.endsWith(u"*@"))
                            && !(region.kind == RegionKind::Comment && sourceText.endsWith(u"*|")));
                }
                if (region.kind == RegionKind::Invalid || (region.kind == RegionKind::Stream && stream != 0)
                    || (region.kind == RegionKind::Meter && slotHasNote)) {
                    appendTokenError(&state, lineNumber, i + 1, QStringLiteral("Invalid Alpha editor directive"),
                                     qMin(region.end - lineStart, line.size()));
                } else if (region.kind == RegionKind::Meter) {
                    state.meterNumerator = region.numerator;
                    state.meterDenominator = region.denominator;
                    state.currentMeasureStartSecond = state.second;
                    appendDistinctSecond(&state.result.measureLineSeconds, state.second);
                } else if (region.kind == RegionKind::Start) {
                    state.result.exportStart = state.second;
                } else if (region.kind == RegionKind::End) {
                    state.result.exportEnd = state.second;
                } else if (region.kind == RegionKind::Stream) {
                    // Parse against a separate clock. Padding the first line preserves
                    // all original columns without manufacturing any beat separators.
                    const QString body = QString(region.contentStart - lineStart, u' ')
                        + sourceText.mid(region.contentStart, region.contentEnd - region.contentStart);
                    auto local = parseInternal(body, strictMode, timingMetadata, state.second, state.bpm,
                                               ++streamCount, authoring, lineBase, region.contentStart - lineStart);
                    for (auto& marker : local.noteMarkers) {
                        marker.stream = streamCount;
                        marker.sourceLine += lineIndex;
                        marker.parseOrder = state.result.noteMarkers.size();
                        if (marker.eachGroupId >= 0) marker.eachGroupId += state.nextEachGroupId;
                        state.result.noteMarkers.append(std::move(marker));
                    }
                    state.nextEachGroupId += local.noteMarkers.size();
                    for (auto& anchor : local.streamBeats) anchor.sourceLine += lineIndex;
                    state.result.streamBeats += local.streamBeats;
                    for (auto& event : local.alphaEvents) event.sourceLine += lineIndex;
                    for (auto& message : local.errors) message.line += lineIndex;
                    for (auto& message : local.warnings) message.line += lineIndex;
                    state.result.alphaEvents += local.alphaEvents;
                    state.result.errors += local.errors;
                    state.result.warnings += local.warnings;
                    state.result.ok &= local.ok;
                    state.result.durationSeconds = qMax(state.result.durationSeconds, local.durationSeconds);
                }
                continue;
            }

            if (ch == QChar('|') && i + 1 < line.size() && line.at(i + 1) == QChar('|')) {
                flushToken(lineNumber);
                if (authoring && lineIndex + 1 == lines.size()) trailingComment = lineBase + i;
                int numerator = 0;
                int denominator = 0;
                if (miacode::simai::parseInlineTimeSignatureComment(
                        line,
                        i,
                        &numerator,
                        &denominator,
                        nullptr)) {
                    state.meterNumerator = numerator;
                    state.meterDenominator = denominator;
                    state.currentMeasureStartSecond = state.second;
                    appendDistinctSecond(&state.result.measureLineSeconds, state.currentMeasureStartSecond);
                }
                break;
            }

            if (ch.isSpace()) {
                flushToken(lineNumber);
                continue;
            }

            if (ch == QChar('(')) {
                flushToken(lineNumber);
                int close = line.indexOf(')', i + 1);
                if (close < 0) {
                    incompleteSlot = true;
                    appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kUnterminatedBpmBlock());
                    break;
                }
                warnDirectiveAfterNote(lineNumber, line, i, close);
                bool bpmOk = false;
                const double bpm = line.mid(i + 1, close - i - 1).trimmed().toDouble(&bpmOk);
                if (!bpmOk || !qIsFinite(bpm) || bpm <= 0.0 || !qIsFinite(240.0 / bpm)) {
                    appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kInvalidBpmValue());
                } else {
                    warnMissingExplicitSubdivision(&state);
                    // Any (bpm) directive restarts the measure phase, even when the
                    // value is unchanged (变BPM 一律重启小节相位). Kept in lockstep
                    // with miacode::timeline::model::Model + ChartNormalization.
                    state.currentMeasureStartSecond = state.second;
                    appendDistinctSecond(&state.result.measureLineSeconds, state.currentMeasureStartSecond);
                    state.bpm = bpm;
                    recordPendingExplicitSubdivision(&state, lineNumber, i + 1, close + 1);
                }
                i = close;
                continue;
            }

            if (ch == QChar('{')) {
                flushToken(lineNumber);
                int close = line.indexOf('}', i + 1);
                if (close < 0) {
                    incompleteSlot = true;
                    appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kUnterminatedBeatBlock());
                    clearPendingExplicitSubdivision(&state);
                    break;
                }
                warnDirectiveAfterNote(lineNumber, line, i, close);
                bool beatsOk = false;
                const int beats = line.mid(i + 1, close - i - 1).trimmed().toInt(&beatsOk);
                if (!beatsOk || beats <= 0) {
                    appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kInvalidBeatValue());
                    clearPendingExplicitSubdivision(&state);
                } else if (beats > 384) {
                    state.beats = beats;
                    clearPendingExplicitSubdivision(&state);
                    if (strictMode) {
                        int warningEndCol = close + 1;
                        while (warningEndCol < line.size() && line.at(warningEndCol) == QChar(',')) {
                            miacode::task::CancellationScope::checkpoint();
                            ++warningEndCol;
                        }
                        appendTokenWarning(
                            &state,
                            lineNumber,
                            i + 1,
                            ValidationMessage::formatBeatValueClamped(beats),
                            warningEndCol
                        );
                    }
                } else if (strictMode && (384 % beats) != 0) {
                    state.beats = beats;
                    clearPendingExplicitSubdivision(&state);
                    appendTokenWarning(
                        &state,
                        lineNumber,
                        i + 1,
                        ValidationMessage::formatStrictBeatValue(beats)
                    );
                } else {
                    state.beats = beats;
                    clearPendingExplicitSubdivision(&state);
                }
                i = close;
                continue;
            }

            if (miacode::alpha::startsCommand(line, i)) {
                flushToken(lineNumber);
                const int start = lineStart + i;
                const int close = miacode::alpha::commandEnd(text, start);
                commandUntil = close >= 0 ? close + 1
                    : lineStart + miacode::alpha::unfinishedCommandEnd(line, i);
                const auto raw = QStringView(text).mid(start, commandUntil - start);
                if (authoring) {
                    incompleteSlot |= close < 0;
                    i = qMin(commandUntil - lineStart, line.size()) - 1;
                    continue;
                }
                const auto command = miacode::alpha::parseCommand(raw, state.second, state.bpm, slotHasNote);
                const int end = qMin(commandUntil - lineStart, line.size());
                if (strictMode) std::fill_n(lines[lineIndex].begin() + i, end - i, u' ');
                if (!command.error.isEmpty()) {
                    const auto prefix = raw.left(command.offset);
                    const int newline = prefix.lastIndexOf(u'\n');
                    const int col = newline < 0 ? i + command.offset + 1 : command.offset - newline;
                    appendTokenError(&state, lineNumber + prefix.count(u'\n'), col, command.error,
                                     col + command.length - 1);
                } else {
                    for (auto event : command.events) {
                        event.stream = stream;
                        event.sourceLine = lineNumber;
                        event.sourceColumn = i + 1;
                        if (event.kind == miacode::alpha::Kind::Hs
                            && event.target == miacode::alpha::Target::Global && event.curve.easing.isEmpty()) {
                            if (!g_allowNegativeHs && event.curve.to.x < 0) {
                                appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kInvalidHsValue(), end);
                                continue;
                            }
                            state.hs = event.curve.to.x;
                        }
                        state.result.alphaEvents.append(event);
                    }
                }
                i = end - 1;
                continue;
            }

            if (ch == u'~') {
                const int end = miacode::alpha::decorationEnd(line, i);
                if (end >= 0) {
                    if (token.isEmpty()) tokenColumn = i + 1;
                    token.append(line.mid(i, end - i + 1));
                    if (strictMode) std::fill_n(lines[lineIndex].begin() + i, end - i + 1, u' ');
                    i = end;
                    continue;
                }
            }
            if (ch == QChar('/')) {
                if (strictMode && i + 1 < line.size() && line.at(i + 1) == QChar('/')) {
                    flushToken(lineNumber);
                    clearPendingLineEndNote();
                    appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kRepeatedSlashSeparator(), i + 2);
                    eachOperandPending = false;
                    pendingSeparatorCol = -1;
                    ++i;
                    continue;
                }
                if (strictMode && !eachOperandPending) {
                    // e.g. ",/7" or a leading '/': nothing to the left.
                    flushToken(lineNumber);
                    clearPendingLineEndNote();
                    appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kSeparatorMissingOperand());
                    pendingSeparatorCol = -1;
                    continue;
                }
                flushToken(lineNumber);
                clearPendingLineEndNote();
                if (strictMode) {
                    pendingSeparatorCol = i + 1;
                    eachOperandPending = false;
                }
                continue;
            }

            if (ch == QChar('`')) {
                int runEnd = i + 1;
                while (runEnd < line.size() && line.at(runEnd) == QChar('`')) {
                    miacode::task::CancellationScope::checkpoint();
                    ++runEnd;
                }
                if (strictMode && !eachOperandPending) {
                    // e.g. ",`7", ",``7", or a leading '`': nothing to the left.
                    flushToken(lineNumber);
                    clearPendingLineEndNote();
                    appendTokenError(&state, lineNumber, i + 1, ValidationMessage::kSeparatorMissingOperand());
                    finalizeEachGroup(&state, currentGroup);
                    currentGroup.clear();
                    pendingSeparatorCol = -1;
                    i = runEnd - 1;
                    continue;
                }
                flushToken(lineNumber);
                clearPendingLineEndNote();
                finalizeEachGroup(&state, currentGroup);
                currentGroup.clear();
                if (strictMode) {
                    pendingSeparatorCol = i + 1;
                    eachOperandPending = false;
                }
                if (stagger) staggerSeconds += (runEnd - i) * noteStepSeconds(state.bpm, 128);
                i = runEnd - 1;
                continue;
            }

            if (ch == QChar(',')) {
                slotHasNote = false;
                if (strictMode && pendingSeparatorCol >= 0) {
                    // e.g. "7/," — the divider has no note on its right.
                    appendTokenError(&state, lineNumber, pendingSeparatorCol, ValidationMessage::kSeparatorMissingOperand());
                }
                eachOperandPending = false;
                pendingSeparatorCol = -1;
                noteSinceComma = false;
                warnMissingExplicitSubdivision(&state);
                flushToken(lineNumber);
                clearPendingLineEndNote();
                lineSawComma = true;
                if (authoring) {
                    captureSlot(position, true);
                    staggerSeconds = 0;
                    state.second += noteStepSeconds(state.bpm, state.beats);
                    continue;
                }
                finalizeEachGroup(&state, currentGroup);
                currentGroup.clear();
                TimelineBeatMarker marker;
                staggerSeconds = 0;
                marker.second = state.second;
                marker.sourceLine = qMax(1, lineNumber);
                marker.sourceCol = qMax(1, i + 1);
                marker.major = false;
                if (!stream) state.result.beatMarkers.append(marker);
                state.result.durationSeconds = qMax(state.result.durationSeconds, state.second);
                state.second += noteStepSeconds(state.bpm, state.beats);
                if (stream) state.result.streamBeats.append({state.second, false, lineNumber, i + 2});
                advanceMeasureLinesTo(state.second);
                continue;
            }

            if (token.isEmpty()
                && (ch == QChar('E') || ch == QChar('e'))
                && lineTailIsTerminalMarker(line, i)) {
                flushToken(lineNumber);
                if (authoring) {
                    captureSlot(position, false);
                    return {};
                }
                warnMissingExplicitSubdivision(&state);
                // Q2 — reset HS at chart-end so any post-terminal logic
                // (or future re-emission) starts from a known baseline.
                state.hs = 1.0;
                break;
            }

            if (token.isEmpty()) {
                tokenColumn = i + 1;
            }
            token.append(ch);
            // A note character supplies the operand a preceding '/' or '`' was
            // waiting for, and becomes the left operand for any following one.
            eachOperandPending = true;
            pendingSeparatorCol = -1;
            noteSinceComma = true;
            slotHasNote = true;
        }

        if (strictMode && pendingSeparatorCol >= 0) {
            // A '/' or '`' at end of line with no following note.
            appendTokenError(&state, lineNumber, pendingSeparatorCol, ValidationMessage::kSeparatorMissingOperand());
        }
        pendingSeparatorCol = -1;
        eachOperandPending = false;

        flushToken(lineNumber);
        warnLineEndNoteMissingComma(lineNumber, lineIndex + 1);
        finalizeEachGroup(&state, currentGroup);
        currentGroup.clear();
    }

    if (authoring) {
        captureSlot(text.size(), false);
        return {};
    }
    warnMissingExplicitSubdivision(&state);

    if (strictMode) {
        runStrictFormatChecks(&state, lines);
    }

    if (stream != 0) return state.result;
    if (streamCount > 0) {
        std::stable_sort(state.result.alphaEvents.begin(), state.result.alphaEvents.end(),
            [](const auto& a, const auto& b) { return a.second < b.second; });
        QHash<qint64, QVector<int>> simultaneous;
        for (int i = 0; i < state.result.noteMarkers.size(); ++i)
            simultaneous[qRound64(state.result.noteMarkers.at(i).second * 1e7)].append(i);
        for (const auto& group : std::as_const(simultaneous)) {
            const int firstStream = state.result.noteMarkers.at(group.first()).stream;
            if (std::any_of(group.begin(), group.end(), [&](int i) {
                    return state.result.noteMarkers.at(i).stream != firstStream;
                })) finalizeEachGroup(&state, group, true);
        }
    }
    std::sort(
        state.result.noteMarkers.begin(),
        state.result.noteMarkers.end(),
        [](const TimelineNoteMarker& a, const TimelineNoteMarker& b) {
            miacode::task::CancellationScope::checkpoint();
            if (!qFuzzyCompare(a.second + 1.0, b.second + 1.0)) {
                return a.second < b.second;
            }
            if (a.lane != b.lane) {
                return a.lane < b.lane;
            }
            return a.sourceLine < b.sourceLine;
        }
    );

    // Classic charts, including scalar nonzero <HS*N>, use MiaCode's
    // existing pad centers. A View chart must line up with its Touch Slides
    // even before the first Alpha command.
    bool usesAlphaScene = streamCount > 0 || std::any_of(
        state.result.alphaEvents.cbegin(), state.result.alphaEvents.cend(), [](const auto& event) {
            return event.kind != miacode::alpha::Kind::Hs || event.target != miacode::alpha::Target::Global
                || event.reset || !event.curve.easing.isEmpty() || event.curve.to.x == 0;
        });
    QHash<int, QHash<qint64, QVector<int>>> slideTraceGroups;
    for (int i = 0; i < state.result.noteMarkers.size(); ++i) {
        miacode::task::CancellationScope::checkpoint();
        const TimelineNoteMarker& marker = state.result.noteMarkers.at(i);
        if (!usesAlphaScene) {
            usesAlphaScene = marker.touchSlide || marker.dZone || !marker.slideJudgeSequences.isEmpty()
                || marker.borrowedPath || marker.touchRadius >= 0 || !marker.headImagePath.isEmpty()
                || !marker.trackImagePath.isEmpty() || marker.type == u"noise"
                || (marker.isFirework && marker.touchPad.isEmpty());
        }
        if ((marker.type != "slide" && marker.type != "wifi") || marker.slideTraceSecond < 0.0) {
            continue;
        }
        const qint64 key = qRound64(marker.slideTraceSecond * 1000000.0);
        slideTraceGroups[marker.eachGroupId][key].append(i);
    }
    for (auto groupIt = slideTraceGroups.cbegin(); groupIt != slideTraceGroups.cend(); ++groupIt) {
        miacode::task::CancellationScope::checkpoint();
        const auto& traceGroups = groupIt.value();
        for (auto traceIt = traceGroups.cbegin(); traceIt != traceGroups.cend(); ++traceIt) {
            miacode::task::CancellationScope::checkpoint();
            const QVector<int>& group = traceIt.value();
            if (group.size() < 2) {
                continue;
            }
            for (int index : group) {
                miacode::task::CancellationScope::checkpoint();
                if (index >= 0 && index < state.result.noteMarkers.size()) {
                    state.result.noteMarkers[index].slideEach = true;
                }
            }
        }
    }

    if (usesAlphaScene) state.result.alphaSource = sourceText;
    miacode::alpha::applyFakeFlags(state.result.noteMarkers, state.result.alphaEvents);
    // The main scan masks stream bodies. A gate from any stream covers
    // the same physical sensor for all simultaneous streams.
    if (state.result.alphaSource.contains(u'X')) miacode::alpha::applyNoiseJudgments(state.result.noteMarkers);

    QHash<int, QVector<TimedMarkerRef>> traceByLane;
    QHash<int, QVector<TimedMarkerRef>> endByLane;
    QHash<QString, TouchWindowBuckets> touchWindowsByPad;
    QHash<int, QVector<TimedMarkerRef>> tapsByLane;
    QHash<int, QVector<TimedMarkerRef>> holdTailsByLane;
    QHash<QString, QVector<TimedMarkerRef>> touchesByPad;
    QHash<int, QVector<TimedMarkerRef>> traceQueriesByLane;
    QHash<int, QVector<TimedMarkerRef>> endQueriesByLane;

    for (int i = 0; i < state.result.noteMarkers.size(); ++i) {
        miacode::task::CancellationScope::checkpoint();
        TimelineNoteMarker& marker = state.result.noteMarkers[i];
        if (usesAlphaScene && (marker.type == u"touch" || marker.type == u"touch_hold")) {
            marker.touchPoint = miacode::alpha::touchPadCenter(marker.touchPad);
            marker.alphaTouchLayout = true;
        }
        if (marker.isMine || (marker.fakeHead && !markerIsSlideLike(marker))) continue;
        if (marker.fakeTrack || marker.trackMine) {
            if (!marker.fakeHead && !marker.headMine && marker.hasHeadStar)
                tapsByLane[miacode::alpha::startSensor(marker)].append(TimedMarkerRef{i, marker.second});
            continue;
        }
        if (marker.type == "tap") {
            tapsByLane[miacode::alpha::startSensor(marker)].append(TimedMarkerRef{i, marker.second});
            continue;
        }
        if (marker.type == "hold" && marker.endSecond >= 0.0) {
            holdTailsByLane[miacode::alpha::startSensor(marker)].append(TimedMarkerRef{i, marker.endSecond});
            continue;
        }
        if (marker.type == "touch") {
            if (!marker.touchPad.isEmpty()) {
                touchesByPad[marker.touchPad.toUpper()].append(TimedMarkerRef{i, marker.second});
            }
            continue;
        }
        if (!markerIsSlideLike(marker)) {
            continue;
        }

        if (marker.slideTraceSecond >= 0.0) {
            traceByLane[miacode::alpha::startSensor(marker)].append(TimedMarkerRef{i, marker.slideTraceSecond});
            traceQueriesByLane[miacode::alpha::startSensor(marker)].append(TimedMarkerRef{i, marker.slideTraceSecond});
            if (marker.hasHeadStar && !marker.fakeHead && !marker.headMine) {
                tapsByLane[miacode::alpha::startSensor(marker)].append(TimedMarkerRef{i, marker.second});
            }

            const QString headPad = miacode::alpha::sensorPad(miacode::alpha::startSensor(marker));
            if (!headPad.isEmpty()) {
                TouchWindowBuckets& buckets = touchWindowsByPad[headPad.toUpper()];
                if (marker.type == "slide") {
                    buckets.slideHead.append(TimedMarkerRef{i, marker.slideTraceSecond});
                } else if (marker.type == "wifi") {
                    buckets.wifiHead.append(TimedMarkerRef{i, marker.slideTraceSecond});
                }
            }
        }

        if (marker.endSecond >= marker.slideTraceSecond) {
            endByLane[miacode::alpha::endSensor(marker)].append(TimedMarkerRef{i, marker.endSecond});
            endQueriesByLane[miacode::alpha::endSensor(marker)].append(TimedMarkerRef{i, marker.endSecond});
        }

        if (marker.type == "slide") {
            const int segmentCount = qMin(
                marker.slideSegmentPadEnterTimes.size(),
                qMin(marker.slideSegmentShootSeconds.size(), marker.slideSegmentDurations.size()));
            for (int segmentIndex = 0; segmentIndex < segmentCount; ++segmentIndex) {
                miacode::task::CancellationScope::checkpoint();
                const double shootSecond = marker.slideSegmentShootSeconds.at(segmentIndex);
                const double durationSecond = marker.slideSegmentDurations.at(segmentIndex);
                for (const MuriPadTimeEntry& entry : marker.slideSegmentPadEnterTimes.at(segmentIndex)) {
                    miacode::task::CancellationScope::checkpoint();
                    if (entry.pad.isEmpty()) {
                        continue;
                    }
                    touchWindowsByPad[entry.pad.toUpper()].padEnter.append(
                        TimedMarkerRef{i, shootSecond + entry.proportion * durationSecond});
                }
            }
        } else if (marker.type == "wifi" && marker.endSecond >= marker.slideTraceSecond) {
            const double durationSecond = marker.endSecond - marker.slideTraceSecond;
            for (const MuriPadTimeEntry& entry : marker.wifiPadEnterTimes) {
                miacode::task::CancellationScope::checkpoint();
                if (entry.pad.isEmpty()) {
                    continue;
                }
                touchWindowsByPad[entry.pad.toUpper()].padEnter.append(
                    TimedMarkerRef{i, marker.slideTraceSecond + entry.proportion * durationSecond});
            }
        }
    }

    for (auto it = traceByLane.begin(); it != traceByLane.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value());
    }
    for (auto it = endByLane.begin(); it != endByLane.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value());
    }
    for (auto it = tapsByLane.begin(); it != tapsByLane.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value());
    }
    for (auto it = holdTailsByLane.begin(); it != holdTailsByLane.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value());
    }
    for (auto it = touchesByPad.begin(); it != touchesByPad.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value());
    }
    for (auto it = traceQueriesByLane.begin(); it != traceQueriesByLane.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value());
    }
    for (auto it = endQueriesByLane.begin(); it != endQueriesByLane.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value());
    }
    for (auto it = touchWindowsByPad.begin(); it != touchWindowsByPad.end(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        sortTimedMarkerRefs(&it.value().slideHead);
        sortTimedMarkerRefs(&it.value().wifiHead);
        sortTimedMarkerRefs(&it.value().padEnter);
    }

    for (auto it = tapsByLane.cbegin(); it != tapsByLane.cend(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        const auto traceIt = traceByLane.constFind(it.key());
        if (traceIt == traceByLane.constEnd()) {
            continue;
        }
        markOpenIntervalMatches(
            traceIt.value(),
            it.value(),
            kTapOnSlideThresholdSeconds,
            kTapOnSlideThresholdSeconds,
            [&state](int markerIndex) {
                state.result.noteMarkers[markerIndex].slideHead = true;
            }
        );
    }

    for (auto it = holdTailsByLane.cbegin(); it != holdTailsByLane.cend(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        const auto traceIt = traceByLane.constFind(it.key());
        if (traceIt == traceByLane.constEnd()) {
            continue;
        }
        markOpenIntervalMatches(
            traceIt.value(),
            it.value(),
            kTapOnSlideThresholdSeconds,
            kTapOnSlideThresholdSeconds,
            [&state](int markerIndex) {
                state.result.noteMarkers[markerIndex].tailOnSlideHead = true;
            }
        );
    }

    for (auto it = touchesByPad.cbegin(); it != touchesByPad.cend(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        const auto bucketIt = touchWindowsByPad.constFind(it.key());
        if (bucketIt == touchWindowsByPad.constEnd()) {
            continue;
        }
        const TouchWindowBuckets& buckets = bucketIt.value();
        const QVector<TimedMarkerRef>& queries = it.value();
        markOpenIntervalMatches(
            buckets.slideHead,
            queries,
            kTouchOnSlideThresholdSeconds,
            kTapOnSlideThresholdSeconds,
            [&state](int markerIndex) {
                state.result.noteMarkers[markerIndex].onSlide = true;
            }
        );
        markOpenIntervalMatches(
            buckets.wifiHead,
            queries,
            kTouchOnSlideThresholdSeconds,
            kTouchOnSlideThresholdSeconds,
            [&state](int markerIndex) {
                state.result.noteMarkers[markerIndex].onSlide = true;
            }
        );
        markOpenIntervalMatches(
            buckets.padEnter,
            queries,
            kTouchOnSlideThresholdSeconds,
            kTouchOnSlideThresholdSeconds,
            [&state](int markerIndex) {
                state.result.noteMarkers[markerIndex].onSlide = true;
            }
        );
    }

    for (auto it = traceQueriesByLane.cbegin(); it != traceQueriesByLane.cend(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        const auto endIt = endByLane.constFind(it.key());
        if (endIt == endByLane.constEnd()) {
            continue;
        }
        markOpenIntervalMatches(
            endIt.value(),
            it.value(),
            kTapOnSlideThresholdSeconds,
            kTapOnSlideThresholdSeconds,
            [&state](int markerIndex) {
                state.result.noteMarkers[markerIndex].afterSlide = true;
            },
            true
        );
    }

    for (auto it = endQueriesByLane.cbegin(); it != endQueriesByLane.cend(); ++it) {
        miacode::task::CancellationScope::checkpoint();
        const auto traceIt = traceByLane.constFind(it.key());
        if (traceIt == traceByLane.constEnd()) {
            continue;
        }
        markOpenIntervalMatches(
            traceIt.value(),
            it.value(),
            kTapOnSlideThresholdSeconds,
            kTapOnSlideThresholdSeconds,
            [&state](int markerIndex) {
                state.result.noteMarkers[markerIndex].beforeSlide = true;
            },
            true
        );
    }

    state.result.durationSeconds = qMax(
        state.result.durationSeconds,
        state.result.noteMarkers.isEmpty() ? 0.0 : state.result.noteMarkers.constLast().second
    );
    return state.result;
}

QString localizeValidationDetail(QString detail, SimaiValidationLocale locale)
{
    if (locale == SimaiValidationLocale::English) {
        return detail;
    }
    const bool japanese = locale == SimaiValidationLocale::Japanese;
    const QString pathMessage = miacode::alpha::localizeInheritanceError(detail, japanese);
    if (!pathMessage.isEmpty()) return pathMessage;
    const QString alphaMessage = miacode::alpha::localize(detail, japanese);
    if (!alphaMessage.isEmpty()) return alphaMessage;

    if (detail == ValidationMessage::kLineEndNoteMissingComma()) {
        return japanese
            ? QStringLiteral("行末のノーツに終わりの ',' がありません")
            : QStringLiteral("行尾音符缺少结尾 ','");
    }

    const QHash<QString, QString>& exactMap =
        japanese ? ValidationMessage::jaExactMap() : ValidationMessage::zhExactMap();
    const auto exactIt = exactMap.constFind(detail);
    if (exactIt != exactMap.constEnd()) {
        return exactIt.value();
    }

    const QHash<QString, QString>& prefixMap =
        japanese ? ValidationMessage::jaPrefixMap() : ValidationMessage::zhPrefixMap();
    for (const QString& prefix : ValidationMessage::zhPrefixOrder()) {
        miacode::task::CancellationScope::checkpoint();
        if (!detail.startsWith(prefix)) {
            continue;
        }
        QString localized = prefixMap.value(prefix) + detail.mid(prefix.size());
        if (prefix == ValidationMessage::kInvalidBeatValueStrictPrefix()) {
            localized.replace(
                ValidationMessage::kStrictDivisorSuffix(),
                japanese
                    ? QStringLiteral("（384 の正の約数である必要があります）")
                    : QStringLiteral("（必须是 384 的正整数约数）")
            );
        }
        return localized;
    }

    return detail;
}

QString validationSeverityPrefix(SimaiValidationSeverity severity, SimaiValidationLocale locale)
{
    if (locale == SimaiValidationLocale::Chinese) {
        return severity == SimaiValidationSeverity::Error
            ? QStringLiteral("[错误]")
            : QStringLiteral("[警告]");
    }
    if (locale == SimaiValidationLocale::Japanese) {
        return severity == SimaiValidationSeverity::Error
            ? QStringLiteral("[エラー]")
            : QStringLiteral("[警告]");
    }
    return severity == SimaiValidationSeverity::Error
        ? QStringLiteral("[ERROR]")
        : QStringLiteral("[WARNING]");
}

}  // namespace

QVector<miacode::alpha::Event> SimaiParseResult::playbackEvents(double firstSeconds) const
{
    if (alphaSource.isEmpty()) return {};
    return miacode::alpha::shiftedEvents(alphaEvents, firstSeconds);
}

bool SimaiParser::isValidHoldDurationSignature(const QString& signature)
{
    bool valid = false;
    parseHoldDurationSignature(signature, 120., &valid);
    return valid;
}

QVector<SimaiAuthoringSlot> SimaiParser::authoringSlots(const QString& text)
{
    QVector<SimaiAuthoringSlot> result;
    parseInternal(text, false, {}, 0.0, kDefaultBpm, 0, &result);
    return result;
}

SimaiParseResult SimaiParser::parseForTimeline(
    const QString& text,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    MC_OP("SimaiParser::parseForTimeline");
    _mc_op_.note(QStringLiteral("text_len=%1").arg(text.size()));
    return parseInternal(text, false, timingMetadata);
}

SimaiParseResult SimaiParser::validateSyntax(
    const QString& text,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    MC_OP("SimaiParser::validateSyntax");
    _mc_op_.note(QStringLiteral("text_len=%1").arg(text.size()));
    SimaiParseResult result = parseInternal(text, true, timingMetadata);
    return result;
}

void SimaiParser::setAllowNegativeHsEnabled(bool enabled)
{
    g_allowNegativeHs = enabled;
}

bool SimaiParser::allowNegativeHsEnabled()
{
    return g_allowNegativeHs;
}

void SimaiParser::localizeValidationReport(SimaiValidationReport& report, SimaiValidationLocale locale)
{
    for (auto& issue : report.issues) {
        miacode::task::CancellationScope::checkpoint();
        issue.displayMessage = QStringLiteral("%1 %2").arg(
            validationSeverityPrefix(issue.severity, locale),
            localizeValidationDetail(issue.rawMessage, locale));
    }
}

SimaiValidationReport SimaiParser::buildValidationReport(
    const QString& text,
    SimaiValidationLocale locale,
    const miacode::simai::SimaiTimingMetadata& timingMetadata)
{
    MC_OP("SimaiParser::buildValidationReport");
    _mc_op_.note(QStringLiteral("text_len=%1 locale=%2")
                     .arg(text.size())
                     .arg(static_cast<int>(locale)));
    SimaiValidationReport report;

    if (text.trimmed().isEmpty()) {
        SimaiValidationIssue issue;
        issue.line = 1;
        issue.col = 1;
        issue.endCol = 1;
        issue.severity = SimaiValidationSeverity::Error;
        issue.rawMessage = ValidationMessage::kChartEmpty();
        report.issues.append(issue);
        report.errorCount = 1;
        report.strictErrorCount = 1;
        report.ok = false;
        localizeValidationReport(report, locale);
        return report;
    }

    const SimaiParseResult strictResult = validateSyntax(text, timingMetadata);

    report.strictNoteCount = strictResult.noteMarkers.size();
    report.strictErrorCount = strictResult.errors.size();

    report.issues.reserve(strictResult.errors.size() + strictResult.warnings.size());
    for (const SimaiMessage& error : strictResult.errors) {
        miacode::task::CancellationScope::checkpoint();
        ++report.errorCount;

        SimaiValidationIssue issue;
        issue.line = error.line;
        issue.col = error.col;
        issue.endCol = error.endCol;
        issue.severity = SimaiValidationSeverity::Error;
        issue.rawMessage = error.message;
        report.issues.append(issue);
    }

    for (const SimaiMessage& warning : strictResult.warnings) {
        miacode::task::CancellationScope::checkpoint();
        ++report.warningCount;

        SimaiValidationIssue issue;
        issue.line = warning.line;
        issue.col = warning.col;
        issue.endCol = warning.endCol;
        issue.severity = SimaiValidationSeverity::Warning;
        issue.rawMessage = warning.message;
        report.issues.append(issue);
    }

    report.ok = (report.errorCount == 0);
    localizeValidationReport(report, locale);
    return report;
}
