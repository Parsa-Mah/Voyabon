// voyabon-editor - headless document/command foundation tests.
#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "voyabon/editor.hpp"

namespace {

using voyabon::editor::CloseResult;
using voyabon::editor::Command;
using voyabon::editor::CommandStack;
using voyabon::editor::DocumentId;
using voyabon::editor::DocumentInfo;
using voyabon::editor::DocumentKind;
using voyabon::editor::DocumentSession;

DocumentId cardId(const std::string& id) {
    return DocumentId{DocumentKind::Card, id};
}

class CounterCommand : public Command {
public:
    explicit CounterCommand(int& value, int delta, std::string name = "change")
        : value_(value), delta_(delta), name_(std::move(name)) {}

    std::string description() const override { return name_; }
    bool apply() override {
        value_ += delta_;
        return true;
    }
    void undo() override { value_ -= delta_; }

private:
    int& value_;
    int delta_;
    std::string name_;
};

class FailingCommand : public Command {
public:
    std::string description() const override { return "fail"; }
    bool apply() override { return false; }
    void undo() override {}
};

}  // namespace

TEST(DocumentSession, OpenActivateDirtyAndClose) {
    DocumentSession session;
    EXPECT_TRUE(session.empty());
    EXPECT_EQ(session.active(), nullptr);

    EXPECT_TRUE(session.open(DocumentInfo{cardId("spark"), "Spark", "e1", false}));
    EXPECT_TRUE(
        session.open(DocumentInfo{DocumentId{DocumentKind::Deck, "aggro"}, "Aggro", {}, false}));
    ASSERT_EQ(session.documents().size(), 2u);
    EXPECT_EQ(session.active()->id.toString(), "deck:aggro");

    EXPECT_TRUE(session.activate(cardId("spark")));
    EXPECT_EQ(session.active()->title, "Spark");

    EXPECT_TRUE(session.markDirty(cardId("spark"), true));
    EXPECT_EQ(session.close(cardId("spark")), CloseResult::Dirty);
    EXPECT_EQ(session.close(cardId("spark"), true), CloseResult::Closed);
    EXPECT_EQ(session.documents().size(), 1u);
    EXPECT_EQ(session.active()->id.toString(), "deck:aggro");

    EXPECT_TRUE(session.setEtag(DocumentId{DocumentKind::Deck, "aggro"}, "e2"));
    EXPECT_TRUE(session.rename(DocumentId{DocumentKind::Deck, "aggro"}, "Aggro Prime"));
    EXPECT_EQ(session.active()->etag, "e2");
    EXPECT_EQ(session.active()->title, "Aggro Prime");

    session.clear();
    EXPECT_TRUE(session.empty());
}

TEST(DocumentSession, OpenExistingActivatesAndReplacesMetadata) {
    DocumentSession session;
    EXPECT_TRUE(session.open(DocumentInfo{cardId("spark"), "Spark", "e1"}));
    EXPECT_TRUE(session.open(DocumentInfo{cardId("mend"), "Mend", {}, false}));
    EXPECT_TRUE(session.open(DocumentInfo{cardId("spark"), "Spark Prime", "e2"}));
    ASSERT_EQ(session.documents().size(), 2u);
    EXPECT_EQ(session.active()->title, "Spark Prime");
    EXPECT_EQ(session.active()->etag, "e2");
}

TEST(CommandStack, ExecuteUndoRedo) {
    int value = 0;
    CommandStack stack;
    EXPECT_FALSE(stack.canUndo());
    EXPECT_FALSE(stack.canRedo());
    EXPECT_FALSE(stack.undo());
    EXPECT_FALSE(stack.redo());

    EXPECT_TRUE(stack.execute(std::make_unique<CounterCommand>(value, 3, "add 3")));
    EXPECT_EQ(value, 3);
    EXPECT_TRUE(stack.canUndo());
    EXPECT_EQ(stack.nextUndoDescription(), "add 3");

    EXPECT_TRUE(stack.execute(std::make_unique<CounterCommand>(value, 2, "add 2")));
    EXPECT_EQ(value, 5);

    EXPECT_TRUE(stack.undo());
    EXPECT_EQ(value, 3);
    EXPECT_TRUE(stack.canRedo());
    EXPECT_EQ(stack.nextRedoDescription(), "add 2");

    EXPECT_TRUE(stack.redo());
    EXPECT_EQ(value, 5);

    EXPECT_TRUE(stack.undo());
    EXPECT_TRUE(stack.undo());
    EXPECT_EQ(value, 0);
    EXPECT_FALSE(stack.canUndo());
}

TEST(CommandStack, FailedApplyIsNotRecorded) {
    int value = 0;
    CommandStack stack;
    EXPECT_FALSE(stack.execute(std::make_unique<FailingCommand>()));
    EXPECT_FALSE(stack.canUndo());
    EXPECT_EQ(value, 0);
}

TEST(CommandStack, HistoryIsBounded) {
    int value = 0;
    CommandStack stack(3);
    for (int i = 0; i < 5; ++i) {
        EXPECT_TRUE(stack.execute(std::make_unique<CounterCommand>(value, 1)));
    }
    EXPECT_EQ(value, 5);
    EXPECT_EQ(stack.undoSize(), 3u);

    EXPECT_TRUE(stack.undo());
    EXPECT_TRUE(stack.undo());
    EXPECT_TRUE(stack.undo());
    EXPECT_FALSE(stack.undo());
    EXPECT_EQ(value, 2);
}

TEST(CommandStack, ExecuteClearsRedo) {
    int value = 0;
    CommandStack stack;
    EXPECT_TRUE(stack.execute(std::make_unique<CounterCommand>(value, 1)));
    EXPECT_TRUE(stack.undo());
    EXPECT_TRUE(stack.canRedo());
    EXPECT_TRUE(stack.execute(std::make_unique<CounterCommand>(value, 5)));
    EXPECT_FALSE(stack.canRedo());
    EXPECT_EQ(value, 5);
}
