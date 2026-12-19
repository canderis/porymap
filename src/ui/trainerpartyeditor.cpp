#include "trainerpartyeditor.h"
#include "project.h"
#include "editor.h"
#include "noscrollcombobox.h"
#include "log.h"
#include "utility.h"
#include "config.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QListView>
#include <QAbstractItemView>
#include <QCompleter>

namespace {

// Draws an icon next to each item in a dropdown, loaded from the item's text only when the row is painted.
// (The Species list has ~1,500 entries, so icons must not all be loaded up front.)
class IconItemDelegate : public QStyledItemDelegate {
public:
    IconItemDelegate(const std::function<QPixmap(const QString&)> &loader, const QSize &iconSize, QObject *parent)
        : QStyledItemDelegate(parent), loader(loader), iconSize(iconSize) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        this->sizing = true; // Don't load icons just to measure rows
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        this->sizing = false;
        return QSize(size.width() + this->iconSize.width() + 6, qMax(size.height(), this->iconSize.height() + 4));
    }

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        if (this->sizing)
            return;
        const QPixmap pixmap = this->loader(index.data(Qt::DisplayRole).toString());
        option->decorationSize = this->iconSize;
        if (!pixmap.isNull()) {
            option->icon = QIcon(pixmap);
        } else {
            // Blank icon so the text lines up with rows that have one
            QPixmap blank(this->iconSize);
            blank.fill(Qt::transparent);
            option->icon = QIcon(blank);
        }
        option->features |= QStyleOptionViewItem::HasDecoration;
    }

private:
    std::function<QPixmap(const QString&)> loader;
    QSize iconSize;
    mutable bool sizing = false;
};

} // namespace

static const int MaxPartySize = 6;
static const int NumMoves = 4;
static const int NumItems = 4;
static const QStringList KnownHeaderKeys = {"Name", "Class", "Pic", "Gender", "Music", "Double Battle", "AI", "Items", "Mugshot"};

TrainerPartyEditor::TrainerPartyEditor(Project *project, const QString &trainerId, QWidget *parent)
    : QDialog(parent), project(project)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle("Trainer Party Editor");
    resize(980, 640);

    if (this->project)
        this->project->loadTrainerEditorData();
    loadFiles();
    buildUi();

    if (!trainerId.isEmpty())
        setTrainer(trainerId);
    else if (!this->combo_trainer->currentText().isEmpty())
        setTrainer(this->combo_trainer->currentText());
}


/*
 * Constant name helpers
 */

// Converts a value as written in the .party file (e.g. "Zigzagoon", "Check Bad Move") to the
// matching constant (SPECIES_ZIGZAGOON, AI_FLAG_CHECK_BAD_MOVE) if one exists, otherwise returns it unchanged.
QString TrainerPartyEditor::normalize(const QString &raw, const QString &prefix, const QStringList &known) {
    const QString value = raw.trimmed();
    if (value.isEmpty() || value.startsWith(prefix))
        return value;

    QString s = value.toUpper();
    s.replace(QChar(0x2640), "_F"); // ♀
    s.replace(QChar(0x2642), "_M"); // ♂
    s.replace(QChar(0x00C9), "E");  // É
    s.remove('\'');
    s.remove('.');
    static const QRegularExpression nonAlnum("[^A-Z0-9]+");
    s.replace(nonAlnum, "_");
    while (s.startsWith('_')) s.remove(0, 1);
    while (s.endsWith('_')) s.chop(1);

    QString candidate = prefix + s;
    if (known.contains(candidate))
        return candidate;
    // "Poke Ball" -> BALL_POKE
    if (candidate.endsWith("_BALL") && known.contains(candidate.chopped(5)))
        return candidate.chopped(5);
    return value;
}

// If the user's choice is just the constant form of what was already in the file, keep the
// file's original spelling so unchanged values don't show up in diffs.
QString TrainerPartyEditor::keepOriginal(const QString &raw, const QString &chosen, const QString &prefix, const QStringList &known) {
    const QString value = chosen.trimmed();
    if (normalize(raw, prefix, known) == value)
        return raw;
    return value;
}


/*
 * UI construction
 */

NoScrollComboBox *TrainerPartyEditor::makeCombo(const QStringList &items, bool allowEmpty) {
    auto combo = new NoScrollComboBox(this);
    combo->setInsertPolicy(QComboBox::NoInsert);
    combo->setMinimumContentsLength(14);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    if (allowEmpty)
        combo->addItem(QString());
    combo->addItems(items);
    return combo;
}

void TrainerPartyEditor::loadFiles() {
    this->files.clear();
    if (!this->project)
        return;
    for (const QString &path : this->project->getTrainerPartyFilepaths()) {
        TrainerPartyFile file;
        QString error;
        if (file.load(path, &error)) {
            this->files.append(file);
        } else {
            logError(QString("Failed to read trainer parties from '%1': %2").arg(path).arg(error));
        }
    }
}

void TrainerPartyEditor::buildUi() {
    auto mainLayout = new QVBoxLayout(this);

    // Trainer picker
    auto pickerLayout = new QHBoxLayout();
    QStringList ids;
    for (const TrainerPartyFile &file : this->files)
        ids.append(file.trainerIds());
    this->combo_trainer = makeCombo(ids, false);
    this->combo_trainer->setMinimumContentsLength(28);
    this->combo_trainer->setToolTip("The trainer to edit. Type to search.");
    connect(this->combo_trainer, &QComboBox::activated, [this](int) {
        const QString id = this->combo_trainer->currentText();
        if (id != this->original.id && !setTrainer(id))
            this->combo_trainer->setTextItem(this->original.id);
    });
    connect(this->combo_trainer, &NoScrollComboBox::editingFinished, [this] {
        const QString id = this->combo_trainer->currentText();
        if (id == this->original.id)
            return;
        if (!setTrainer(id))
            this->combo_trainer->setTextItem(this->original.id);
    });
    this->label_file = new QLabel(this);
    this->label_file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pickerLayout->addWidget(new QLabel("Trainer", this));
    pickerLayout->addWidget(this->combo_trainer);
    pickerLayout->addWidget(this->label_file, 1);
    mainLayout->addLayout(pickerLayout);

    if (this->files.isEmpty()) {
        mainLayout->addWidget(new QLabel("No trainer party (.party) files were found. Check the 'data_trainer_parties' path in the project settings.", this));
    }

    auto contentLayout = new QHBoxLayout();
    contentLayout->addWidget(buildTrainerPanel());
    contentLayout->addWidget(buildPartyPanel(), 1);
    mainLayout->addLayout(contentLayout, 1);

    // Bottom buttons
    auto buttonLayout = new QHBoxLayout();
    auto button_open = new QPushButton("Open in Text Editor", this);
    connect(button_open, &QPushButton::clicked, this, &TrainerPartyEditor::openInTextEditor);
    this->button_save = new QPushButton("Save", this);
    this->button_save->setDefault(true);
    connect(this->button_save, &QPushButton::clicked, [this] { save(); });
    auto button_close = new QPushButton("Close", this);
    connect(button_close, &QPushButton::clicked, this, &QDialog::close);
    buttonLayout->addWidget(button_open);
    buttonLayout->addStretch(1);
    buttonLayout->addWidget(this->button_save);
    buttonLayout->addWidget(button_close);
    mainLayout->addLayout(buttonLayout);
}

QWidget *TrainerPartyEditor::buildTrainerPanel() {
    const auto &data = this->project->trainerEditorData;

    auto group = new QGroupBox("Trainer", this);
    auto layout = new QVBoxLayout(group);

    this->label_pic_preview = new QLabel(this);
    this->label_pic_preview->setFixedSize(128, 128);
    this->label_pic_preview->setAlignment(Qt::AlignCenter);
    this->label_pic_preview->setToolTip("The selected trainer pic");
    layout->addWidget(this->label_pic_preview, 0, Qt::AlignHCenter);

    auto form = new QFormLayout();

    this->edit_name = new QLineEdit(this);
    this->combo_class = makeCombo(data.trainerClasses);
    this->combo_pic = makeCombo(data.trainerPics);
    this->combo_gender = makeCombo({"Male", "Female"});
    this->combo_music = makeCombo(data.encounterMusic);
    this->combo_double = makeCombo({"No", "Yes"});
    this->combo_mugshot = makeCombo({"Purple", "Green", "Pink", "Blue", "Yellow"});
    form->addRow("Name", this->edit_name);
    form->addRow("Class", this->combo_class);
    form->addRow("Pic", this->combo_pic);
    addIcons(this->combo_pic, [this](const QString &pic) { return this->project->getTrainerPic(pic); }, QSize(48, 48));
    connect(this->combo_pic, &QComboBox::currentTextChanged, this, &TrainerPartyEditor::updatePicPreview);
    form->addRow("Gender", this->combo_gender);
    form->addRow("Music", this->combo_music);
    form->addRow("Double Battle", this->combo_double);
    form->addRow("Mugshot", this->combo_mugshot);

    auto itemsLayout = new QGridLayout();
    for (int i = 0; i < NumItems; i++) {
        auto combo = makeCombo(this->project->itemNames);
        this->combos_items.append(combo);
        itemsLayout->addWidget(combo, i / 2, i % 2);
    }
    form->addRow("Items", itemsLayout);
    layout->addLayout(form);

    layout->addWidget(new QLabel("AI Flags", this));
    this->list_ai = new QListWidget(this);
    this->list_ai->setMinimumHeight(120);
    layout->addWidget(this->list_ai, 2);

    layout->addWidget(new QLabel("Other settings (Key: Value, one per line)", this));
    this->edit_other_header = new QPlainTextEdit(this);
    this->edit_other_header->setToolTip("Trainer settings not covered above (e.g. Battle Type, Starting Status). Kept exactly as written.");
    this->edit_other_header->setMaximumHeight(70);
    layout->addWidget(this->edit_other_header);

    group->setMinimumWidth(340);
    group->setMaximumWidth(400);
    return group;
}

QWidget *TrainerPartyEditor::buildPartyPanel() {
    const auto &data = this->project->trainerEditorData;

    auto group = new QGroupBox("Team", this);
    auto layout = new QHBoxLayout(group);

    // Party list and buttons
    auto listLayout = new QVBoxLayout();
    this->list_party = new QListWidget(this);
    this->list_party->setIconSize(QSize(32, 32));
    this->list_party->setMaximumWidth(230);
    connect(this->list_party, &QListWidget::currentRowChanged, [this](int row) {
        if (this->loading)
            return;
        commitMonUi();
        this->currentMonIndex = row;
        loadMonUi(row);
        updateButtons();
    });
    listLayout->addWidget(this->list_party, 1);

    auto buttonGrid = new QGridLayout();
    this->button_add = new QPushButton("Add", this);
    this->button_remove = new QPushButton("Remove", this);
    this->button_up = new QPushButton("Move Up", this);
    this->button_down = new QPushButton("Move Down", this);
    buttonGrid->addWidget(this->button_add, 0, 0);
    buttonGrid->addWidget(this->button_remove, 0, 1);
    buttonGrid->addWidget(this->button_up, 1, 0);
    buttonGrid->addWidget(this->button_down, 1, 1);
    listLayout->addLayout(buttonGrid);
    layout->addLayout(listLayout);

    connect(this->button_add, &QPushButton::clicked, [this] {
        commitMonUi();
        if (this->party.length() >= MaxPartySize)
            return;
        TrainerMon mon;
        mon.level = this->party.isEmpty() ? QString("5") : this->party.last().level;
        mon.ivs = "0 HP / 0 Atk / 0 Def / 0 SpA / 0 SpD / 0 Spe"; // The game's default is 31, the editor's is 0
        this->party.append(mon);
        refreshPartyList();
        selectMon(this->party.length() - 1);
        this->combo_species->setFocus();
    });
    connect(this->button_remove, &QPushButton::clicked, [this] {
        int index = this->currentMonIndex;
        if (index < 0 || index >= this->party.length())
            return;
        this->party.removeAt(index);
        this->currentMonIndex = -1;
        refreshPartyList();
        selectMon(qMin(index, int(this->party.length()) - 1));
    });
    auto move = [this](int delta) {
        commitMonUi();
        int index = this->currentMonIndex;
        int target = index + delta;
        if (index < 0 || target < 0 || target >= this->party.length())
            return;
        this->party.swapItemsAt(index, target);
        this->currentMonIndex = -1;
        refreshPartyList();
        selectMon(target);
    };
    connect(this->button_up, &QPushButton::clicked, [move] { move(-1); });
    connect(this->button_down, &QPushButton::clicked, [move] { move(1); });

    // Pokémon details
    this->widget_mon = new QWidget(this);
    auto monLayout = new QVBoxLayout(this->widget_mon);
    auto form = new QFormLayout();
    this->combo_species = makeCombo(this->project->speciesNames, false);
    addIcons(this->combo_species, [this](const QString &species) {
        return species.isEmpty() ? QPixmap() : this->project->getSpeciesIcon(species);
    }, QSize(32, 32));
    this->edit_nickname = new QLineEdit(this);
    this->edit_nickname->setMaxLength(12);
    this->combo_mon_gender = makeCombo({"Random", "M", "F"}, false);
    this->combo_mon_gender->setEditable(false);
    this->spin_level = new QSpinBox(this);
    this->spin_level->setRange(1, 100);
    this->combo_item = makeCombo(this->project->itemNames);
    this->combo_ability = makeCombo(data.abilities);
    this->combo_nature = makeCombo(data.natures);
    this->combo_ball = makeCombo(data.balls);
    this->combo_ball->lineEdit()->setPlaceholderText("Trainer class default");
    this->check_shiny = new QCheckBox(this);
    form->addRow("Species", this->combo_species);
    form->addRow("Nickname", this->edit_nickname);
    form->addRow("Gender", this->combo_mon_gender);
    form->addRow("Level", this->spin_level);
    form->addRow("Held Item", this->combo_item);
    form->addRow("Ability", this->combo_ability);
    form->addRow("Nature", this->combo_nature);
    form->addRow("Ball", this->combo_ball);
    form->addRow("Shiny", this->check_shiny);
    monLayout->addLayout(form);

    auto movesGroup = new QGroupBox("Moves", this);
    auto movesLayout = new QGridLayout(movesGroup);
    for (int i = 0; i < NumMoves; i++) {
        auto combo = makeCombo(data.moves);
        this->combos_moves.append(combo);
        movesLayout->addWidget(combo, i / 2, i % 2);
    }
    monLayout->addWidget(movesGroup);

    auto statsGroup = new QGroupBox("IVs / EVs", this);
    auto statsLayout = new QGridLayout(statsGroup);
    const QStringList &stats = TrainerMon::statNames();
    for (int i = 0; i < stats.length(); i++) {
        statsLayout->addWidget(new QLabel(stats.at(i), this), 0, i + 1, Qt::AlignCenter);
        auto iv = new QSpinBox(this);
        iv->setRange(0, 31);
        auto ev = new QSpinBox(this);
        ev->setRange(0, 255);
        this->spins_ivs.append(iv);
        this->spins_evs.append(ev);
        statsLayout->addWidget(iv, 1, i + 1);
        statsLayout->addWidget(ev, 2, i + 1);
    }
    statsLayout->addWidget(new QLabel("IVs", this), 1, 0);
    statsLayout->addWidget(new QLabel("EVs", this), 2, 0);
    monLayout->addWidget(statsGroup);
    monLayout->addStretch(1);

    // Keep the list entry (icon, species, level) in sync while editing.
    auto updateListEntry = [this] {
        if (this->loading)
            return;
        commitMonUi();
        refreshPartyList();
        refreshDefaults(); // Default moves/ability depend on species and level
    };
    connect(this->combo_species, &QComboBox::currentTextChanged, updateListEntry);
    connect(this->spin_level, QOverload<int>::of(&QSpinBox::valueChanged), updateListEntry);

    // Once the user edits a field that was showing the game's default, it becomes a real value.
    connect(this->combo_ability, &QComboBox::currentTextChanged, [this] {
        if (this->loading || !this->abilityIsDefault) return;
        this->abilityIsDefault = false;
        setDefaultStyle(this->combo_ability, false, QString());
    });
    connect(this->combo_nature, &QComboBox::currentTextChanged, [this] {
        if (this->loading || !this->natureIsDefault) return;
        this->natureIsDefault = false;
        setDefaultStyle(this->combo_nature, false, QString());
    });
    for (NoScrollComboBox *combo : this->combos_moves) {
        connect(combo, &QComboBox::currentTextChanged, [this] {
            if (this->loading || !this->movesAreDefault) return;
            this->movesAreDefault = false;
            for (NoScrollComboBox *move : this->combos_moves)
                setDefaultStyle(move, false, QString());
        });
    }

    auto scroll = new QScrollArea(this);
    scroll->setWidget(this->widget_mon);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll, 1);
    return group;
}


/*
 * Loading / saving
 */

bool TrainerPartyEditor::setTrainer(const QString &trainerId) {
    if (trainerId == this->original.id && this->currentFileIndex >= 0)
        return true;

    int fileIndex = -1;
    for (int i = 0; i < this->files.length(); i++) {
        if (this->files.at(i).contains(trainerId)) {
            fileIndex = i;
            break;
        }
    }
    if (fileIndex < 0) {
        QMessageBox::warning(this, "Trainer Not Found",
                             QString("'%1' wasn't found in any trainer party file.").arg(trainerId));
        return false;
    }
    if (this->currentFileIndex >= 0 && !maybeSave())
        return false;

    this->currentFileIndex = fileIndex;
    this->original = this->files.at(fileIndex).trainer(trainerId);
    loadTrainerUi();
    return true;
}

void TrainerPartyEditor::loadTrainerUi() {
    const auto &data = this->project->trainerEditorData;
    const TrainerPartyFile &file = this->files.at(this->currentFileIndex);
    const Trainer &t = this->original;

    this->loading = true;
    this->combo_trainer->setTextItem(t.id);
    QString relativePath = QDir(this->project->root).relativeFilePath(file.filepath());
    this->label_file->setText(QString("%1, line %2").arg(relativePath).arg(file.lineNumber(t.id)));
    setWindowTitle(QString("Trainer Party Editor - %1").arg(t.id));

    this->edit_name->setText(t.headerValue("Name"));
    this->combo_class->setTextItem(normalize(t.headerValue("Class"), "TRAINER_CLASS_", data.trainerClasses));
    this->combo_pic->setTextItem(normalize(t.headerValue("Pic"), "TRAINER_PIC_", data.trainerPics));
    this->combo_gender->setTextItem(t.headerValue("Gender"));
    this->combo_music->setTextItem(normalize(t.headerValue("Music"), "TRAINER_ENCOUNTER_MUSIC_", data.encounterMusic));
    this->combo_double->setTextItem(t.headerValue("Double Battle"));
    this->combo_mugshot->setTextItem(t.headerValue("Mugshot"));

    QStringList items = t.headerValue("Items").split('/', Qt::SkipEmptyParts);
    for (int i = 0; i < NumItems; i++)
        this->combos_items.at(i)->setTextItem(normalize(items.value(i), "ITEM_", this->project->itemNames));

    // AI flags: checked flags first, then the rest.
    this->list_ai->clear();
    QStringList checked;
    for (const QString &flag : t.headerValue("AI").split('/', Qt::SkipEmptyParts))
        checked.append(normalize(flag, "AI_FLAG_", data.aiFlags));
    QStringList allFlags = checked;
    for (const QString &flag : data.aiFlags) {
        if (!allFlags.contains(flag))
            allFlags.append(flag);
    }
    for (const QString &flag : allFlags) {
        auto item = new QListWidgetItem(flag, this->list_ai);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(checked.contains(flag) ? Qt::Checked : Qt::Unchecked);
        item->setToolTip(data.aiFlagDescriptions.value(flag, Util::toHtmlParagraph(QString("<b>%1</b><br><i>Not defined in %2.</i>")
                                                                                   .arg(flag.toHtmlEscaped())
                                                                                   .arg(projectConfig.getFilePath(ProjectFilePath::constants_battle_ai)))));
    }

    QStringList otherLines;
    for (const auto &pair : t.header) {
        if (pair.first.isEmpty())
            otherLines.append(pair.second);
        else if (!KnownHeaderKeys.contains(pair.first))
            otherLines.append(QString("%1: %2").arg(pair.first).arg(pair.second));
    }
    this->edit_other_header->setPlainText(otherLines.join("\n"));

    this->party = t.party;
    this->currentMonIndex = -1;
    this->loading = false;

    refreshPartyList();
    selectMon(this->party.isEmpty() ? -1 : 0);
}

void TrainerPartyEditor::refreshPartyList() {
    const bool wasLoading = this->loading;
    this->loading = true;
    const int row = this->currentMonIndex;
    this->list_party->clear();
    for (const TrainerMon &mon : this->party) {
        QString species = normalize(mon.species, "SPECIES_", this->project->speciesNames);
        QString label = species.isEmpty() ? QString("(choose species)") : species;
        if (!mon.nickname.isEmpty())
            label = QString("%1 (%2)").arg(mon.nickname).arg(label);
        label += QString("\nLv. %1").arg(mon.level.isEmpty() ? QString("100") : mon.level);
        auto item = new QListWidgetItem(label, this->list_party);
        if (!species.isEmpty())
            item->setIcon(this->project->getSpeciesIcon(species));
    }
    this->list_party->setCurrentRow(row);
    this->loading = wasLoading;
    updateButtons();
}

void TrainerPartyEditor::selectMon(int index) {
    this->loading = true;
    this->list_party->setCurrentRow(index);
    this->loading = false;
    this->currentMonIndex = index;
    loadMonUi(index);
    updateButtons();
}

void TrainerPartyEditor::updateButtons() {
    const int index = this->currentMonIndex;
    const bool valid = index >= 0 && index < this->party.length();
    this->button_add->setEnabled(this->currentFileIndex >= 0 && this->party.length() < MaxPartySize);
    this->button_remove->setEnabled(valid);
    this->button_up->setEnabled(valid && index > 0);
    this->button_down->setEnabled(valid && index < this->party.length() - 1);
    this->button_save->setEnabled(this->currentFileIndex >= 0);
}

void TrainerPartyEditor::loadMonUi(int index) {
    const auto &data = this->project->trainerEditorData;
    const bool valid = index >= 0 && index < this->party.length();
    this->widget_mon->setEnabled(valid);
    if (!valid)
        return;

    const TrainerMon &mon = this->party.at(index);
    this->loading = true;
    this->combo_species->setTextItem(normalize(mon.species, "SPECIES_", this->project->speciesNames));
    this->edit_nickname->setText(mon.nickname);
    this->combo_mon_gender->setCurrentIndex(mon.gender.isEmpty() ? 0 : qMax(0, this->combo_mon_gender->findText(mon.gender)));
    this->spin_level->setValue(mon.level.isEmpty() ? 100 : mon.level.toInt());
    this->combo_item->setTextItem(normalize(mon.item, "ITEM_", this->project->itemNames));
    const QString species = normalize(mon.species, "SPECIES_", this->project->speciesNames);
    this->abilityIsDefault = mon.ability.isEmpty();
    if (this->abilityIsDefault)
        this->combo_ability->setTextItem(speciesAbilities(species).value(0));
    else
        this->combo_ability->setTextItem(normalize(mon.ability, "ABILITY_", data.abilities));
    setDefaultStyle(this->combo_ability, this->abilityIsDefault, defaultAbilityToolTip(species));

    this->natureIsDefault = mon.nature.isEmpty();
    this->combo_nature->setTextItem(this->natureIsDefault ? QString("NATURE_HARDY") : normalize(mon.nature, "NATURE_", data.natures));
    setDefaultStyle(this->combo_nature, this->natureIsDefault, "Not set in the file, so the game uses NATURE_HARDY.");
    this->combo_ball->setTextItem(normalize(mon.ball, "BALL_", data.balls));
    this->check_shiny->setChecked(mon.shiny.compare("Yes", Qt::CaseInsensitive) == 0);
    this->movesAreDefault = mon.moves.isEmpty();
    const QStringList moves = this->movesAreDefault ? defaultMoves(species, this->spin_level->value()) : mon.moves;
    const QString movesToolTip = QString("Not set in the file, so the game gives the last 4 moves learned by level %1. "
                                         "Changing any move sets all four.").arg(this->spin_level->value());
    for (int i = 0; i < NumMoves; i++) {
        this->combos_moves.at(i)->setTextItem(normalize(moves.value(i), "MOVE_", data.moves));
        setDefaultStyle(this->combos_moves.at(i), this->movesAreDefault, movesToolTip);
    }

    const QMap<QString, int> ivs = TrainerMon::parseStats(mon.ivs);
    const QMap<QString, int> evs = TrainerMon::parseStats(mon.evs);
    const QStringList &stats = TrainerMon::statNames();
    for (int i = 0; i < stats.length(); i++) {
        // The editor defaults IVs to 0. (A Pokémon with no IVs line has 31s in game, so it gets 0s written on save.)
        this->spins_ivs.at(i)->setValue(ivs.value(stats.at(i), mon.ivs.isEmpty() ? 0 : 31));
        this->spins_evs.at(i)->setValue(evs.value(stats.at(i), 0));
    }
    this->loading = false;
}

void TrainerPartyEditor::commitMonUi() {
    const int index = this->currentMonIndex;
    if (index < 0 || index >= this->party.length() || !this->widget_mon->isEnabled())
        return;

    const auto &data = this->project->trainerEditorData;
    TrainerMon &mon = this->party[index];

    mon.species = keepOriginal(mon.species, this->combo_species->currentText(), "SPECIES_", this->project->speciesNames);
    mon.nickname = this->edit_nickname->text().trimmed();
    mon.gender = this->combo_mon_gender->currentIndex() <= 0 ? QString() : this->combo_mon_gender->currentText();

    const int level = this->spin_level->value();
    if (!(mon.level.isEmpty() && level == 100) && mon.level.toInt() != level)
        mon.level = QString::number(level);

    mon.item = keepOriginal(mon.item, this->combo_item->currentText(), "ITEM_", this->project->itemNames);
    // Fields still showing the game's default stay unset. Clearing a field returns it to the default.
    if (!this->abilityIsDefault)
        mon.ability = keepOriginal(mon.ability, this->combo_ability->currentText(), "ABILITY_", data.abilities);
    if (!this->natureIsDefault)
        mon.nature = keepOriginal(mon.nature, this->combo_nature->currentText(), "NATURE_", data.natures);
    mon.ball = keepOriginal(mon.ball, this->combo_ball->currentText(), "BALL_", data.balls);

    const bool wasShiny = mon.shiny.compare("Yes", Qt::CaseInsensitive) == 0;
    if (this->check_shiny->isChecked() != wasShiny)
        mon.shiny = this->check_shiny->isChecked() ? "Yes" : (mon.shiny.isEmpty() ? QString() : QString("No"));

    QStringList moves;
    for (int i = 0; i < NumMoves && !this->movesAreDefault; i++) {
        const QString chosen = this->combos_moves.at(i)->currentText().trimmed();
        if (!chosen.isEmpty() && chosen != "MOVE_NONE")
            moves.append(keepOriginal(mon.moves.value(i), chosen, "MOVE_", data.moves));
    }
    // Preserve any moves beyond the 4 shown (unusual, but don't lose them).
    for (int i = NumMoves; i < mon.moves.length(); i++)
        moves.append(mon.moves.at(i));
    if (!this->movesAreDefault)
        mon.moves = moves;

    // IVs default to 31 and EVs to 0 when not written. Only rewrite the line if the values changed.
    const QStringList &stats = TrainerMon::statNames();
    QMap<QString, int> ivs, evs, oldIvs, oldEvs;
    const QMap<QString, int> parsedIvs = TrainerMon::parseStats(mon.ivs);
    const QMap<QString, int> parsedEvs = TrainerMon::parseStats(mon.evs);
    for (int i = 0; i < stats.length(); i++) {
        ivs.insert(stats.at(i), this->spins_ivs.at(i)->value());
        evs.insert(stats.at(i), this->spins_evs.at(i)->value());
        oldIvs.insert(stats.at(i), parsedIvs.value(stats.at(i), 31));
        oldEvs.insert(stats.at(i), parsedEvs.value(stats.at(i), 0));
    }
    if (ivs != oldIvs)
        mon.ivs = TrainerMon::formatStats(ivs);
    if (evs != oldEvs) {
        QMap<QString, int> nonZero;
        for (auto it = evs.constBegin(); it != evs.constEnd(); it++) {
            if (it.value() != 0)
                nonZero.insert(it.key(), it.value());
        }
        mon.evs = TrainerMon::formatStats(nonZero);
    }
}

Trainer TrainerPartyEditor::buildTrainer() {
    commitMonUi();
    const auto &data = this->project->trainerEditorData;
    const Trainer &orig = this->original;

    QMap<QString, QString> known;
    QString name = this->edit_name->text().trimmed();
    known["Name"] = (name == orig.headerValue("Name")) ? orig.headerValue("Name") : name;
    known["Class"] = keepOriginal(orig.headerValue("Class"), this->combo_class->currentText(), "TRAINER_CLASS_", data.trainerClasses);
    known["Pic"] = keepOriginal(orig.headerValue("Pic"), this->combo_pic->currentText(), "TRAINER_PIC_", data.trainerPics);
    known["Gender"] = this->combo_gender->currentText().trimmed();
    known["Music"] = keepOriginal(orig.headerValue("Music"), this->combo_music->currentText(), "TRAINER_ENCOUNTER_MUSIC_", data.encounterMusic);
    known["Double Battle"] = this->combo_double->currentText().trimmed();
    known["Mugshot"] = this->combo_mugshot->currentText().trimmed();

    // Items
    QStringList origItems = orig.headerValue("Items").split('/', Qt::SkipEmptyParts);
    QStringList items;
    for (int i = 0; i < NumItems; i++) {
        const QString chosen = this->combos_items.at(i)->currentText().trimmed();
        if (!chosen.isEmpty() && chosen != "ITEM_NONE")
            items.append(keepOriginal(origItems.value(i).trimmed(), chosen, "ITEM_", this->project->itemNames));
    }
    QStringList trimmedOrigItems;
    for (const QString &item : origItems)
        trimmedOrigItems.append(item.trimmed());
    known["Items"] = (items == trimmedOrigItems) ? orig.headerValue("Items") : items.join(" / ");

    // AI flags
    QStringList checkedFlags;
    for (int i = 0; i < this->list_ai->count(); i++) {
        if (this->list_ai->item(i)->checkState() == Qt::Checked)
            checkedFlags.append(this->list_ai->item(i)->text());
    }
    QStringList origFlags;
    for (const QString &flag : orig.headerValue("AI").split('/', Qt::SkipEmptyParts))
        origFlags.append(normalize(flag, "AI_FLAG_", data.aiFlags));
    known["AI"] = (QSet<QString>(checkedFlags.begin(), checkedFlags.end()) == QSet<QString>(origFlags.begin(), origFlags.end()))
                ? orig.headerValue("AI") : checkedFlags.join(" / ");

    // Other header lines from the text box
    QList<QPair<QString, QString>> others;
    static const QRegularExpression keyValueRe("^([^:]+):\\s*(.*)$");
    for (const QString &line : this->edit_other_header->toPlainText().split('\n')) {
        if (line.trimmed().isEmpty())
            continue;
        auto match = keyValueRe.match(line.trimmed());
        if (match.hasMatch() && !KnownHeaderKeys.contains(match.captured(1).trimmed()))
            others.append(qMakePair(match.captured(1).trimmed(), match.captured(2).trimmed()));
        else if (!match.hasMatch())
            others.append(qMakePair(QString(), line));
    }

    // Rebuild the header in its original order, appending anything new at the end.
    QList<QPair<QString, QString>> header;
    QSet<QString> doneKnown;
    QList<bool> usedOthers(others.length(), false);
    for (const auto &pair : orig.header) {
        if (!pair.first.isEmpty() && KnownHeaderKeys.contains(pair.first)) {
            if (!known.value(pair.first).isEmpty())
                header.append(qMakePair(pair.first, known.value(pair.first)));
            doneKnown.insert(pair.first);
        } else {
            for (int i = 0; i < others.length(); i++) {
                if (!usedOthers.at(i) && others.at(i).first == pair.first && (!pair.first.isEmpty() || others.at(i).second == pair.second)) {
                    header.append(others.at(i));
                    usedOthers[i] = true;
                    break;
                }
            }
        }
    }
    for (const QString &key : KnownHeaderKeys) {
        if (!doneKnown.contains(key) && !known.value(key).isEmpty())
            header.append(qMakePair(key, known.value(key)));
    }
    for (int i = 0; i < others.length(); i++) {
        if (!usedOthers.at(i))
            header.append(others.at(i));
    }

    Trainer t = orig;
    t.header = header;
    t.party = this->party;
    return t;
}

bool TrainerPartyEditor::hasUnsavedChanges() {
    if (this->currentFileIndex < 0)
        return false;
    return !buildTrainer().sameContent(this->original);
}

bool TrainerPartyEditor::maybeSave() {
    if (!hasUnsavedChanges())
        return true;
    auto result = QMessageBox::question(this, "Unsaved Changes",
                                        QString("Save changes to %1?").arg(this->original.id),
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                        QMessageBox::Save);
    if (result == QMessageBox::Cancel)
        return false;
    if (result == QMessageBox::Save)
        return save();
    return true;
}

bool TrainerPartyEditor::save() {
    if (this->currentFileIndex < 0 || !this->project)
        return false;

    Trainer t = buildTrainer();
    if (t.party.isEmpty() || t.party.length() > MaxPartySize) {
        QMessageBox::warning(this, "Invalid Team", QString("A trainer must have between 1 and %1 Pokémon.").arg(MaxPartySize));
        return false;
    }
    for (int i = 0; i < t.party.length(); i++) {
        if (t.party.at(i).species.trimmed().isEmpty() || t.party.at(i).species == "SPECIES_NONE") {
            QMessageBox::warning(this, "Invalid Team", QString("Pokémon %1 needs a species.").arg(i + 1));
            selectMon(i);
            return false;
        }
    }
    if (t.headerValue("Name").isEmpty() || t.headerValue("Pic").isEmpty()) {
        QMessageBox::warning(this, "Invalid Trainer", "A trainer needs a Name and a Pic.");
        return false;
    }
    if (t.sameContent(this->original))
        return true;

    TrainerPartyFile &file = this->files[this->currentFileIndex];
    file.setTrainer(t);
    QString error;
    if (!this->project->saveTrainerPartyFile(file, &error)) {
        QMessageBox::critical(this, "Save Failed", QString("Failed to write '%1': %2").arg(file.filepath()).arg(error));
        return false;
    }
    logInfo(QString("Saved trainer party for %1 to '%2'").arg(t.id).arg(file.filepath()));

    // Reload from the saved text so the editor matches the file exactly.
    const int monIndex = this->currentMonIndex;
    this->original = file.trainer(t.id);
    this->party = this->original.party;
    this->currentMonIndex = -1;
    refreshPartyList();
    selectMon(qMin(monIndex, int(this->party.length()) - 1));
    this->label_file->setText(QString("%1, line %2 (saved)")
                              .arg(QDir(this->project->root).relativeFilePath(file.filepath()))
                              .arg(file.lineNumber(t.id)));
    return true;
}

void TrainerPartyEditor::openInTextEditor() {
    if (this->currentFileIndex < 0)
        return;
    const TrainerPartyFile &file = this->files.at(this->currentFileIndex);
    Editor::openInTextEditor(file.filepath(), file.lineNumber(this->original.id));
}

void TrainerPartyEditor::closeEvent(QCloseEvent *event) {
    if (maybeSave()) {
        event->accept();
    } else {
        event->ignore();
    }
}


/*
 * Game defaults for unset fields
 */

// Species data, falling back to the base species for forms with no data of their own
// (e.g. SPECIES_ALCREMIE_GMAX -> SPECIES_ALCREMIE).
QStringList TrainerPartyEditor::speciesAbilities(const QString &species) const {
    const auto &data = this->project->trainerEditorData;
    QString name = species;
    while (!name.isEmpty()) {
        auto it = data.speciesAbilities.constFind(name);
        if (it != data.speciesAbilities.constEnd()) {
            QStringList abilities;
            for (const QString &ability : it.value())
                abilities.append(ability == "ABILITY_NONE" ? QString() : ability);
            return abilities;
        }
        int underscore = name.lastIndexOf('_');
        if (underscore <= QString("SPECIES").length()) break;
        name.truncate(underscore);
    }
    return QStringList();
}

QList<QPair<int, QString>> TrainerPartyEditor::speciesLearnset(const QString &species) const {
    const auto &data = this->project->trainerEditorData;
    QString name = species;
    while (!name.isEmpty()) {
        auto it = data.speciesLearnsets.constFind(name);
        if (it != data.speciesLearnsets.constEnd())
            return it.value();
        int underscore = name.lastIndexOf('_');
        if (underscore <= QString("SPECIES").length()) break;
        name.truncate(underscore);
    }
    return {};
}

// Mirrors GiveBoxMonInitialMoveset: the last 4 distinct level-up moves learned at or below the level,
// skipping level 0 (evolution) moves.
QStringList TrainerPartyEditor::defaultMoves(const QString &species, int level) const {
    QStringList moves;
    for (const auto &entry : speciesLearnset(species)) {
        if (entry.first > level)
            break;
        if (entry.first == 0 || moves.contains(entry.second))
            continue;
        if (moves.length() >= NumMoves)
            moves.removeFirst();
        moves.append(entry.second);
    }
    return moves;
}

QString TrainerPartyEditor::defaultAbilityToolTip(const QString &species) const {
    QStringList abilities = speciesAbilities(species);
    const QString first = abilities.value(0);
    QStringList normal, all;
    for (int i = 0; i < abilities.length(); i++) {
        if (abilities.at(i).isEmpty() || all.contains(abilities.at(i))) continue;
        all.append(abilities.at(i));
        if (i < 2) normal.append(abilities.at(i));
    }
    switch (this->project->trainerEditorData.randomAbilityMode) {
    case 0:  return QString("Not set in the file, so the game uses the species' first ability, %1 (B_TRAINER_MON_RANDOM_ABILITY is 0).").arg(first);
    case 2:  return QString("Not set in the file, so the game picks randomly from: %1 (B_TRAINER_MON_RANDOM_ABILITY is 2).").arg(all.join(", "));
    default: return QString("Not set in the file, so the game picks randomly from: %1.").arg(normal.join(", "));
    }
}

void TrainerPartyEditor::setDefaultStyle(NoScrollComboBox *combo, bool isDefault, const QString &defaultToolTip) {
    if (combo->lineEdit())
        combo->lineEdit()->setStyleSheet(isDefault ? "color: gray; font-style: italic;" : QString());
    combo->setToolTip(isDefault ? Util::toHtmlParagraph(defaultToolTip) : QString());
}

// Updates fields that are showing defaults after the species or level changes.
void TrainerPartyEditor::refreshDefaults() {
    const int index = this->currentMonIndex;
    if (index < 0 || index >= this->party.length())
        return;
    const auto &data = this->project->trainerEditorData;
    const QString species = normalize(this->party.at(index).species, "SPECIES_", this->project->speciesNames);
    const bool wasLoading = this->loading;
    this->loading = true;
    if (this->abilityIsDefault) {
        this->combo_ability->setTextItem(speciesAbilities(species).value(0));
        setDefaultStyle(this->combo_ability, true, defaultAbilityToolTip(species));
    }
    if (this->movesAreDefault) {
        const int level = this->spin_level->value();
        const QStringList moves = defaultMoves(species, level);
        const QString toolTip = QString("Not set in the file, so the game gives the last 4 moves learned by level %1. "
                                        "Changing any move sets all four.").arg(level);
        for (int i = 0; i < NumMoves; i++) {
            this->combos_moves.at(i)->setTextItem(normalize(moves.value(i), "MOVE_", data.moves));
            setDefaultStyle(this->combos_moves.at(i), true, toolTip);
        }
    }
    this->loading = wasLoading;
}


/*
 * Sprites in dropdowns
 */

void TrainerPartyEditor::addIcons(NoScrollComboBox *combo, const std::function<QPixmap(const QString&)> &loader, const QSize &listIconSize) {
    combo->setItemDelegate(new IconItemDelegate(loader, listIconSize, combo));
    if (auto listView = qobject_cast<QListView*>(combo->view()))
        listView->setUniformItemSizes(true);
    if (combo->completer() && combo->completer()->popup()) {
        combo->completer()->popup()->setItemDelegate(new IconItemDelegate(loader, listIconSize, combo->completer()->popup()));
        if (auto popupView = qobject_cast<QListView*>(combo->completer()->popup()))
            popupView->setUniformItemSizes(true);
    }

    // Show the selected item's icon in the closed dropdown.
    combo->setIconSize(QSize(32, 32));
    connect(combo, &QComboBox::currentTextChanged, combo, [combo, loader](const QString &text) {
        const int index = combo->findText(text);
        if (index < 0)
            return;
        const QPixmap pixmap = loader(text);
        if (!pixmap.isNull())
            combo->setItemIcon(index, QIcon(pixmap));
    });
}

void TrainerPartyEditor::updatePicPreview() {
    const auto &data = this->project->trainerEditorData;
    const QString pic = normalize(this->combo_pic->currentText(), "TRAINER_PIC_", data.trainerPics);
    const QPixmap pixmap = this->project->getTrainerPic(pic);
    if (pixmap.isNull()) {
        this->label_pic_preview->clear();
        return;
    }
    this->label_pic_preview->setPixmap(pixmap.scaled(this->label_pic_preview->size(), Qt::KeepAspectRatio, Qt::FastTransformation));
}
