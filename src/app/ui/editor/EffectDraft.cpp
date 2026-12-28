#include "app/ui/editor/EffectDraft.h"

#include "app/services/ApplicationServices.h"
#include "core/chart/alpha/AlphaCommandCatalog.h"
#include "core/chart/model/TimelineMarkerOffset.h"

#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace miacode::ui {

EffectDraft::EffectDraft(QObject* parent) : QObject(parent)
{
    coalesce_.setSingleShot(true);
    coalesce_.setInterval(12);
    connect(&coalesce_, &QTimer::timeout, this, &EffectDraft::render);
    connect(&watcher_, &QFutureWatcher<Picture>::finished, this, [this] {
        const bool latest = running_ == change_;
        running_ = 0;
        if (!current() || !error_.isEmpty()) return;
        if (!latest) {
            coalesce_.stop();
            render();
            return;
        }
        runtime_->showEffectPreview(watcher_.result(), second() + offset_);
    });
}

EffectDraft::~EffectDraft()
{
    close(false);
}

QString EffectDraft::name() const
{
    const int separator = command_.indexOf(u'*');
    return separator > 1 ? command_.mid(1, separator - 1).trimmed().toUpper() : QString();
}

QStringList EffectDraft::names() const
{
    QStringList result;
    for (const auto& raw : alpha::completions()) result.append(raw.section(u'*', 0, 0));
    return result;
}

QVariantList EffectDraft::fields() const
{
    QVariantList result;
    for (const auto& field : fields_) {
        result.append(QVariantMap{
            {QStringLiteral("label"), field.label}, {QStringLiteral("control"), field.control},
            {QStringLiteral("target"), field.target}, {QStringLiteral("choices"), field.choices},
            {QStringLiteral("minimum"), field.minimum}, {QStringLiteral("maximum"), field.maximum},
            {QStringLiteral("step"), field.step}});
    }
    return result;
}

QStringList EffectDraft::values() const
{
    QStringList result;
    for (const auto& field : fields_) result.append(field.value(command_));
    return result;
}

bool EffectDraft::current() const
{
    return available() && editor_ && preview_ && runtime_ && document_
        && editor_->documentSession() == document_ && document_->currentDifficultyId() == difficulty_
        && document_->documentRevision() == revision_ && document_->documentOpenGeneration() == generation_;
}

void EffectDraft::begin(ScintillaEditorBridge* editor, QObject* preview)
{
    cancel();
    editor_ = editor;
    preview_ = qobject_cast<PreviewModel*>(preview);
    runtime_ = preview_ ? qobject_cast<PreviewRuntime*>(preview_->runtime()) : nullptr;
    document_ = editor_ ? editor_->documentSession() : nullptr;
    if (!document_ || !runtime_ || editor_->imeComposing()) return;

    command_.clear();
    error_.clear();
    text_ = editor_->editorText();
    site_ = editor::effectSiteAt(text_, editor_->cursorPosition());
    if (!site_.valid() || text_ != document_->chartText()) {
        error_ = qtTrId("effect.no_beat");
        emit siteChanged();
        emit commandChanged();
        return;
    }
    revision_ = document_->documentRevision();
    generation_ = document_->documentOpenGeneration();
    difficulty_ = document_->currentDifficultyId();
    first_ = timeline::offset::parsedFirstSeconds(document_->currentDifficultyOffset());
    savedPosition_ = preview_->positionSeconds();
    resume_ = preview_->playing();
    active_ = true;
    if (resume_) preview_->setPlaying(false);
    preview_->setPositionSeconds(qMax(0., second()));

    const auto check = [this] {
        if (!active_ || (current() && !preview_->playing())) return;
        close(false);
        emit invalidated();
    };
    connect(document_, &DocumentModel::documentStateChanged, this, check);
    connect(document_, &DocumentModel::currentDifficultyChanged, this, check);
    connect(preview_, &PreviewModel::playingChanged, this, check);
    emit siteChanged();
    if (editing()) setCommand(text_.mid(site_.start, site_.length));
    else choose(QStringLiteral("SV"));
}

void EffectDraft::choose(const QString& name)
{
    const auto value = editor::effectTemplate(name);
    if (!value.isEmpty()) setCommand(value);
}

void EffectDraft::setCommand(const QString& command)
{
    if (!current()) return;
    const auto previous = name();
    command_ = command;
    validate(true);
    if (previous != name() && error_.isEmpty() && offset_ == 0) {
        // A fade or typewriter is invisible on its very first frame.
        const auto type = alpha::commandKind(name());
        if (type == alpha::Kind::Text || type == alpha::Kind::JLine || type == alpha::Kind::Expand)
            setOffset(.25);
    }
}

void EffectDraft::setValue(int index, const QString& value)
{
    if (!current() || index < 0 || index >= fields_.size()) return;
    auto& field = fields_[index];
    const auto replacement = field.encode(value, command_);
    if (replacement == QStringView(command_).mid(field.start, field.length)) return;
    const auto kind = alpha::commandKind(name());
    if (field.label == u"curve" && index + 1 < fields_.size() && fields_[index + 1].label == u"power"
        && !replacement.startsWith(u"ease", Qt::CaseInsensitive)) {
        // Only easein, easeout and easeinout take a fifth argument.
        const auto& power = fields_[index + 1];
        auto next = command_;
        setCommand(next.replace(field.start, power.start + power.length - field.start, replacement));
        return;
    }
    if (field.label == u"progression" || field.label == u"target") {
        auto next = command_;
        setCommand(next.replace(field.start, field.length, replacement));
        return;
    }
    if (index == 0 && field.label == u"mode" && (kind == alpha::Kind::Filter || kind == alpha::Kind::Media
            || kind == alpha::Kind::Expand)) {
        // Some switches change the arity. Never leave a tuple with missing
        // required arguments just because the user picked another mode.
        auto next = command_;
        next.replace(field.start, field.length, replacement);
        if (replacement == u"False") {
            next = u'<' + name() + QStringLiteral("*(False)>");
        } else if (field.value(command_).compare(u"False", Qt::CaseInsensitive) == 0) {
            next = editor::effectTemplate(name());
            if (replacement == u"True" && name() == u"FLIP")
                next = QStringLiteral("<FLIP*(True,45)>");
            if (replacement == u"Instant")
                next.replace(QStringLiteral("(True,"), QStringLiteral("(Instant,"));
        }
        // Preserve the user's color, strength and other settings when
        // switching between persistent and timed filters.
        if (replacement == u"Instant" && !alpha::parseCommand(next, 0., 120., false).error.isEmpty()) {
            const int end = next.lastIndexOf(u')');
            next.insert(end, QStringLiteral(",8:1"));
        } else if (replacement == u"True" && name() == u"FLIP" && fields_.size() > 2) {
            const int comma = next.lastIndexOf(u',');
            next.remove(comma, next.lastIndexOf(u')') - comma);
        }
        setCommand(next);
        return;
    }
    // A progression control covers a complete tuple, its child controls
    // refer to individual values. Keep the outer span in sync as well.
    for (int i = 0; i < index; ++i) {
        auto& parent = fields_[i];
        if (parent.label == u"progression" && field.start >= parent.start
            && field.start < parent.start + parent.length)
            parent.length += replacement.size() - field.length;
    }
    command_.replace(field.start, field.length, replacement);
    const int delta = replacement.size() - field.length;
    field.length += delta;
    for (int i = index + 1; i < fields_.size(); ++i) fields_[i].start += delta;
    // Keep live delegates, mouse grabs and IME preedits intact while typing.
    validate(false);
}

void EffectDraft::setOffset(double value)
{
    if (!qIsFinite(value) || offset_ == value) return;
    offset_ = value;
    emit offsetChanged();
    if (current()) runtime_->setEffectPreviewTime(second() + offset_);
}

void EffectDraft::validate(bool rebuild)
{
    ++change_;
    const auto parsed = alpha::parseCommand(command_, site_.second, 120., false);
    error_ = parsed.error;
    if (!error_.isEmpty()) {
        const auto locale = uiValidationLocale();
        if (locale != SimaiValidationLocale::English) {
            const auto message = alpha::localize(error_, locale == SimaiValidationLocale::Japanese);
            if (!message.isEmpty()) error_ = message;
        }
    } else if (command_.isEmpty() || !command_.startsWith(u'<')
               || alpha::commandEnd(command_, 0) != command_.size() - 1 || parsed.events.isEmpty()) {
        error_ = qtTrId("effect.single_command");
    }
    if (rebuild) {
        fields_ = error_.isEmpty() ? editor::effectFields(command_) : QVector<editor::EffectField>();
        emit fieldsChanged();
    }
    emit commandChanged();
    if (error_.isEmpty() && !coalesce_.isActive() && !running_) coalesce_.start();
}

void EffectDraft::render()
{
    if (running_ || !current() || !error_.isEmpty()) return;
    running_ = change_;
    // Limit parsing to a single running job. Drag events replace the pending
    // input, never enqueue a full chart for every pointer movement.
    watcher_.setFuture(QtConcurrent::run([text = text_, site = site_, command = command_, first = first_]() mutable -> Picture {
        text.replace(site.start, site.length, command);
        auto parsed = SimaiParser::parseForTimeline(text);
        auto result = std::make_shared<PreviewRuntime::EffectPreview>();
        result->notes = timeline::offset::shiftedNoteMarkers(parsed.noteMarkers, first,
            timeline::offset::NonFiniteHandling::PassThrough);
        result->events = parsed.playbackEvents(first);
        result->hasDecorations = preview::scene::PreviewFrameState::containsDecorations(result->notes);
        auto stats = std::make_shared<preview::scene::PreviewProgressStatsCache>();
        stats->rebuild(result->notes);
        result->stats = std::move(stats);
        return result;
    }));
}

bool EffectDraft::apply()
{
    if (!current() || !error_.isEmpty() || editor_->imeComposing() || editor_->editorText() != text_) return false;
    const auto edit = site_.replace(command_);
    const bool changed = site_.length != command_.size() || text_.mid(site_.start, site_.length) != command_;
    const double anchor = qMax(0., second());
    close(false);
    if (preview_ && !qFuzzyCompare(preview_->positionSeconds(), anchor)) preview_->setPositionSeconds(anchor);
    return !changed || editor_->applyEffectEdit(edit);
}

void EffectDraft::cancel()
{
    close(true);
}

void EffectDraft::close(bool restore)
{
    if (!active_) return;
    const bool returnToPosition = restore && current() && !preview_->playing();
    active_ = false;
    ++change_;
    coalesce_.stop();
    if (document_) disconnect(document_, nullptr, this, nullptr);
    if (preview_) disconnect(preview_, nullptr, this, nullptr);
    if (runtime_) runtime_->clearEffectPreview();
    if (returnToPosition) {
        preview_->setPositionSeconds(savedPosition_);
        if (resume_) preview_->setPlaying(true);
    }
    text_.clear();
    fields_.clear();
    offset_ = 0;
    emit offsetChanged();
    emit fieldsChanged();
    emit siteChanged();
}

}  // namespace miacode::ui
