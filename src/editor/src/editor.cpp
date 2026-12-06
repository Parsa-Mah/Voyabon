// voyabon-editor - headless document/command foundation implementation.
#include "voyabon/editor.hpp"

#include <algorithm>
#include <utility>

namespace voyabon::editor {

const char* documentKindName(DocumentKind kind) {
    switch (kind) {
        case DocumentKind::Project:
            return "project";
        case DocumentKind::Card:
            return "card";
        case DocumentKind::Deck:
            return "deck";
        case DocumentKind::Asset:
            return "asset";
        case DocumentKind::CardTemplate:
            return "card-template";
        case DocumentKind::Simulation:
            return "simulation";
        case DocumentKind::Replay:
            return "replay";
    }
    return "unknown";
}

std::string DocumentId::toString() const {
    return std::string(documentKindName(kind)) + ":" + id;
}

bool DocumentSession::open(DocumentInfo info) {
    if (info.id.id.empty()) return false;
    if (auto* existing = find(info.id)) {
        *existing = std::move(info);
        return activate(existing->id);
    }
    documents_.push_back(std::move(info));
    activeIndex_ = documents_.size() - 1;
    return true;
}

CloseResult DocumentSession::close(const DocumentId& id, bool force) {
    const auto it = std::find_if(documents_.begin(), documents_.end(),
                                 [&id](const DocumentInfo& doc) { return doc.id == id; });
    if (it == documents_.end()) return CloseResult::NotFound;
    if (it->dirty && !force) return CloseResult::Dirty;

    const std::size_t index = static_cast<std::size_t>(std::distance(documents_.begin(), it));
    documents_.erase(it);
    if (documents_.empty()) {
        activeIndex_ = 0;
    } else if (activeIndex_ > index) {
        --activeIndex_;
    } else if (activeIndex_ >= documents_.size()) {
        activeIndex_ = documents_.size() - 1;
    }
    return CloseResult::Closed;
}

bool DocumentSession::activate(const DocumentId& id) {
    for (std::size_t i = 0; i < documents_.size(); ++i) {
        if (documents_[i].id == id) {
            activeIndex_ = i;
            return true;
        }
    }
    return false;
}

const DocumentInfo* DocumentSession::active() const {
    if (documents_.empty() || activeIndex_ >= documents_.size()) return nullptr;
    return &documents_[activeIndex_];
}

DocumentInfo* DocumentSession::active() {
    if (documents_.empty() || activeIndex_ >= documents_.size()) return nullptr;
    return &documents_[activeIndex_];
}

const DocumentInfo* DocumentSession::find(const DocumentId& id) const {
    for (const auto& doc : documents_) {
        if (doc.id == id) return &doc;
    }
    return nullptr;
}

DocumentInfo* DocumentSession::find(const DocumentId& id) {
    for (auto& doc : documents_) {
        if (doc.id == id) return &doc;
    }
    return nullptr;
}

bool DocumentSession::markDirty(const DocumentId& id, bool dirty) {
    auto* doc = find(id);
    if (doc == nullptr) return false;
    doc->dirty = dirty;
    return true;
}

bool DocumentSession::setEtag(const DocumentId& id, std::string etag) {
    auto* doc = find(id);
    if (doc == nullptr) return false;
    doc->etag = std::move(etag);
    return true;
}

bool DocumentSession::rename(const DocumentId& id, std::string title) {
    auto* doc = find(id);
    if (doc == nullptr) return false;
    doc->title = std::move(title);
    return true;
}

void DocumentSession::clear() {
    documents_.clear();
    activeIndex_ = 0;
}

CommandStack::CommandStack(std::size_t maxHistory)
    : maxHistory_(maxHistory == 0 ? 1 : maxHistory) {}

void CommandStack::trim(std::vector<std::unique_ptr<Command>>& stack, std::size_t maxHistory) {
    if (stack.size() <= maxHistory) return;
    const std::size_t excess = stack.size() - maxHistory;
    stack.erase(stack.begin(), stack.begin() + static_cast<std::ptrdiff_t>(excess));
}

bool CommandStack::execute(std::unique_ptr<Command> command) {
    if (!command || !command->apply()) return false;
    undo_.push_back(std::move(command));
    trim(undo_, maxHistory_);
    redo_.clear();
    return true;
}

bool CommandStack::undo() {
    if (undo_.empty()) return false;
    auto command = std::move(undo_.back());
    undo_.pop_back();
    command->undo();
    redo_.push_back(std::move(command));
    trim(redo_, maxHistory_);
    return true;
}

bool CommandStack::redo() {
    if (redo_.empty()) return false;
    auto command = std::move(redo_.back());
    redo_.pop_back();
    if (!command->apply()) {
        redo_.push_back(std::move(command));
        return false;
    }
    undo_.push_back(std::move(command));
    trim(undo_, maxHistory_);
    return true;
}

std::string CommandStack::nextUndoDescription() const {
    return undo_.empty() ? std::string{} : undo_.back()->description();
}

std::string CommandStack::nextRedoDescription() const {
    return redo_.empty() ? std::string{} : redo_.back()->description();
}

void CommandStack::clear() {
    undo_.clear();
    redo_.clear();
}

}  // namespace voyabon::editor
