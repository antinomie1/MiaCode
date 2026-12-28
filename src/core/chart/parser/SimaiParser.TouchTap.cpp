void parseTouchToken(ParseState* state, const QString& token, int lineNumber, int column, QVector<int>* groupIndices)
{
    if (state == nullptr || token.isEmpty()) {
        return;
    }

    if (const QString fullwidthIssue = detectFullwidthSyntaxIssueMessage(token); !fullwidthIssue.isEmpty()) {
        appendTokenError(state, lineNumber, column, fullwidthIssue, column + token.size() - 1);
        return;
    }

    QString normalizedToken = token;
    if (normalizedToken.size() >= 2
        && normalizedToken.at(0).toUpper() == QChar('C')
        && (normalizedToken.at(1) == QChar('1') || normalizedToken.at(1) == QChar('2'))) {
        // Both lenient and strict accept C1/C2 as aliases for C, so the
        // preview pipeline and the validation pipeline agree on what gets
        // rendered. Strict additionally flags it as non-canonical, since
        // the canonical form is plain C. The English literal here must
        // match kNonCanonicalCenterTouchPrefix() in Driver.cpp so the
        // ZH localization map picks it up.
        normalizedToken.remove(1, 1);
        if (state->strictMode) {
            appendTokenWarning(
                state,
                lineNumber,
                column,
                QString("Non-canonical center touch token (use C): %1").arg(token)
            );
        }
    }

    QString durationSignature;
    bool hasHold = false;
    bool hasFirework = false;
    bool hasBreak = false;
    bool hasMine = false;
    bool hasNonCanonicalHoldModifierPlacement = false;
    QString errorMessage;
    int errorOffset = 0;
    if (!parseTouchSuffix(
            normalizedToken,
            &durationSignature,
            &hasHold,
            &hasFirework,
            &hasBreak,
            &hasMine,
            &hasNonCanonicalHoldModifierPlacement,
            &errorMessage, errorOffset)) {
        if (errorOffset > 0 && token.size() > normalizedToken.size()) ++errorOffset;  // C1 / C2 alias
        appendTokenError(state, lineNumber, column + errorOffset,
                         errorMessage.isEmpty() ? QString("Invalid touch token: %1").arg(token) : errorMessage);
        return;
    }

    TimelineNoteMarker marker;
    marker.second = state->second;
    marker.sourceLine = lineNumber;
    marker.sourceCol = qMax(1, column);
    marker.lane = 9;
    marker.endLane = 9;
    marker.type = "touch";
    marker.touchPoint = touchPointForToken(normalizedToken);
    marker.touchPad = touchPadForToken(normalizedToken);
    marker.isBreak = hasBreak;
    marker.isFirework = hasFirework;
    marker.isMine = hasMine;

    if (hasHold) {
        double durationSecond = 0.0;
        // beta51+ — empty signature means "no [...] given" or "[]" — both treated
        // as duration 0. Matches the tap-hold path's handling of `1h`. Only
        // attempt the bpm-aware fraction/seconds parse when there's actually
        // something inside the brackets.
        if (!durationSignature.isEmpty()) {
            bool durationOk = false;
            durationSecond = parseHoldDurationSignature(durationSignature, state->bpm, &durationOk);
            if (!durationOk) {
                appendTokenError(state, lineNumber, column + token.indexOf(u'['),
                                 QString("Invalid touch-hold duration: %1").arg(token), column + token.indexOf(u']'));
                return;
            }
        }
        marker.type = "touch_hold";
        marker.endSecond = marker.second + qMax(0.0, durationSecond);
        if (state->strictMode && hasNonCanonicalHoldModifierPlacement) {
            appendTokenWarning(
                state,
                lineNumber,
                column,
                QString("Non-canonical hold modifier placement: %1").arg(token)
            );
        }
    }

    appendNote(state, marker, groupIndices);
}

void parseTapOrHoldToken(ParseState* state, const QString& token, int lineNumber, int column, QVector<int>* groupIndices)
{
    if (state == nullptr || token.isEmpty() || !isDigitLane(token.at(0))) {
        return;
    }

    if (const QString fullwidthIssue = detectFullwidthSyntaxIssueMessage(token); !fullwidthIssue.isEmpty()) {
        appendTokenError(state, lineNumber, column, fullwidthIssue, column + token.size() - 1);
        return;
    }

    if (tokenContainsSlideShape(token)) {
        parseSlideToken(state, token, lineNumber, column, groupIndices);
        return;
    }

    TimelineNoteMarker marker;
    marker.second = state->second;
    marker.sourceLine = lineNumber;
    marker.sourceCol = qMax(1, column);
    marker.lane = token.at(0).digitValue();
    marker.endLane = marker.lane;
    marker.type = "tap";
    marker.dZone = token.size() > 1 && token.at(1) == u'd';
    const int modifierStart = marker.dZone ? 2 : 1;
    if (const int misplaced = token.indexOf(u'd', modifierStart); misplaced >= 0) {
        appendTokenError(state, lineNumber, column + misplaced, QStringLiteral("Place d once immediately after the lane"));
        return;
    }
    const QString suffix = token.mid(modifierStart);
    const int openBracket = suffix.indexOf('[');
    const int closeBracket = suffix.indexOf(']');
    const bool hasOpenBracket = openBracket >= 0;
    const bool hasCloseBracket = closeBracket >= 0;
    if (hasOpenBracket != hasCloseBracket) {
        appendTokenError(state, lineNumber, column, QString("Invalid hold duration: %1").arg(token));
        return;
    }
    if (hasOpenBracket) {
        if (closeBracket <= openBracket
            || suffix.indexOf('[', openBracket + 1) >= 0
            || suffix.indexOf(']', closeBracket + 1) >= 0) {
            appendTokenError(state, lineNumber, column, QString("Invalid hold duration: %1").arg(token));
            return;
        }
    }

    const QString prefixModifiers = hasOpenBracket ? suffix.left(openBracket) : suffix;
    const QString suffixModifiers = hasOpenBracket ? suffix.mid(closeBracket + 1) : QString();
    bool hasNonCanonicalHoldModifierPlacement = false;
    if (suffixModifiers.contains(QChar('h'), Qt::CaseInsensitive)) {
        appendTokenError(state, lineNumber, column, QString("Invalid hold modifier sequence: %1").arg(token));
        return;
    }

    if (token.count(u'$') > 2) {
        int third = token.indexOf(u'$');
        third = token.indexOf(u'$', third + 1);
        third = token.indexOf(u'$', third + 1);
        appendTokenError(state, lineNumber, column + third, QStringLiteral("A star tap accepts one or two dollar signs"));
        return;
    }

    TapModifierState modifierState;
    int invalid = 0;
    if (!parseTapModifierSequence(prefixModifiers, suffixModifiers, &modifierState, &invalid)) {
        if (hasOpenBracket && invalid >= prefixModifiers.size()) invalid += closeBracket - openBracket + 1;
        appendTokenError(state, lineNumber, column + modifierStart + invalid,
                         QString("Invalid hold modifier sequence: %1").arg(token));
        return;
    }

    const bool hasHold = modifierState.hasHold;
    marker.tapUsesStarMaterial = modifierState.tapUsesStarMaterial;
    marker.tapStarDouble = modifierState.tapStarDouble;
    marker.isBreak = modifierState.hasBreak;
    marker.isEx = modifierState.hasEx;
    marker.isMine = modifierState.hasMine;
    marker.isFirework = modifierState.hasFirework;

    if (!hasHold && hasOpenBracket) {
        appendTokenError(state, lineNumber, column, QString("Invalid hold duration: %1").arg(token));
        return;
    }

    if (hasHold) {
        double durationSecond = 0.0;
        bool durationOk = true;
        if (hasOpenBracket) {
            if (!suffixModifiers.isEmpty()) {
                hasNonCanonicalHoldModifierPlacement = true;
            }
            durationSecond = parseHoldDurationSignature(tokenInsideBrackets(token), state->bpm, &durationOk);
        }
        if (!durationOk) {
            appendTokenError(state, lineNumber, column + modifierStart + openBracket,
                             QString("Invalid hold duration: %1").arg(token), column + modifierStart + closeBracket);
            return;
        }

        marker.type = "hold";
        marker.endSecond = marker.second + qMax(0.0, durationSecond);
        if (state->strictMode && hasOpenBracket && hasNonCanonicalHoldModifierPlacement) {
            appendTokenWarning(
                state,
                lineNumber,
                column,
                QString("Non-canonical hold modifier placement: %1").arg(token)
            );
        }
    }

    appendNote(state, marker, groupIndices);
}

