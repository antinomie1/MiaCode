#pragma once

#include <QQuickItem>
#include <memory>

namespace miacode::ui {

class PreviewModel;
class ScintillaEditorBridge;

// A transparent child of the Scintilla item. It never owns focus,
// changes a selection or invalidates the editor's cached text.
class ScintillaPlaybackFill final : public QQuickItem
{
public:
    ScintillaPlaybackFill(ScintillaEditorBridge& editor, PreviewModel& source);
    ~ScintillaPlaybackFill() override;

    PreviewModel* source() const;
    void syncViewport();
    void reset();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    void sample();
    void placeNotes(bool reuse = false);

    struct Data;
    std::unique_ptr<Data> data_;
    ScintillaEditorBridge& editor_;
};

}  // namespace miacode::ui
