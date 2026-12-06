// voyabon-editor - headless document/command foundation for the editor shell.
//
// The GUI is a view over these models. Keeping them ImGui-free makes tab,
// selection, dirty-state, and undo/redo behavior testable without a display.
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace voyabon::editor {

enum class DocumentKind { Project, Card, Deck, Asset, CardTemplate, Simulation, Replay };

const char* documentKindName(DocumentKind kind);

struct DocumentId {
    DocumentKind kind = DocumentKind::Project;
    std::string id;

    bool operator==(const DocumentId& other) const { return kind == other.kind && id == other.id; }
    bool operator!=(const DocumentId& other) const { return !(*this == other); }
    bool operator<(const DocumentId& other) const {
        if (kind != other.kind) return static_cast<int>(kind) < static_cast<int>(other.kind);
        return id < other.id;
    }

    std::string toString() const;
};

struct DocumentInfo {
    DocumentId id;
    std::string title;
    std::string etag;
    bool dirty = false;
};

enum class CloseResult { Closed, NotFound, Dirty };

/// Open document tabs, active selection, dirty state, and versions.
class DocumentSession {
public:
    /// Open (or activate) a document. Returns false only for an empty id.
    bool open(DocumentInfo info);

    /// Close a document. A dirty document is refused unless `force` is true.
    CloseResult close(const DocumentId& id, bool force = false);

    bool activate(const DocumentId& id);
    const DocumentInfo* active() const;
    DocumentInfo* active();
    const DocumentInfo* find(const DocumentId& id) const;
    DocumentInfo* find(const DocumentId& id);

    bool markDirty(const DocumentId& id, bool dirty);
    bool setEtag(const DocumentId& id, std::string etag);
    bool rename(const DocumentId& id, std::string title);

    const std::vector<DocumentInfo>& documents() const { return documents_; }
    bool empty() const { return documents_.empty(); }
    void clear();

private:
    std::vector<DocumentInfo> documents_;
    std::size_t activeIndex_ = 0;
};

/// One reversible editor operation. `apply` is called on execute and redo;
/// `undo` reverses the most recent apply.
class Command {
public:
    virtual ~Command() = default;
    virtual std::string description() const = 0;
    virtual bool apply() = 0;
    virtual void undo() = 0;
};

/// Bounded undo/redo stack. Failed applies are not recorded.
class CommandStack {
public:
    explicit CommandStack(std::size_t maxHistory = 64);

    bool execute(std::unique_ptr<Command> command);
    bool undo();
    bool redo();

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    std::size_t undoSize() const { return undo_.size(); }
    std::size_t redoSize() const { return redo_.size(); }
    std::string nextUndoDescription() const;
    std::string nextRedoDescription() const;
    void clear();

private:
    static void trim(std::vector<std::unique_ptr<Command>>& stack, std::size_t maxHistory);

    std::vector<std::unique_ptr<Command>> undo_;
    std::vector<std::unique_ptr<Command>> redo_;
    std::size_t maxHistory_ = 64;
};

}  // namespace voyabon::editor
