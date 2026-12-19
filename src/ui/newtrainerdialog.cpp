#include "newtrainerdialog.h"
#include "project.h"
#include "map.h"
#include "noscrollcombobox.h"
#include "iconitemdelegate.h"
#include "trainerparty.h"
#include "trainerpartyeditor.h"
#include "utility.h"
#include "log.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QVBoxLayout>

NewTrainerDialog::NewTrainerDialog(Project *project, Map *map, const QString &objectGfx, int currentSight, QWidget *parent)
    : QDialog(parent), project(project), map(map)
{
    setWindowTitle(map ? "Set Up Trainer" : "New Trainer");
    setMinimumWidth(520);
    project->loadTrainerEditorData();
    const auto &data = project->trainerEditorData;

    this->partyFiles = project->getTrainerPartyFilepaths();
    for (const QString &path : this->partyFiles) {
        TrainerPartyFile file;
        if (file.load(path))
            for (const QString &id : file.trainerIds())
                if (!TrainerPartyEditor::isPlaceholderTrainer(id)) this->existingIds.append(id);
    }

    auto layout = new QVBoxLayout(this);
    auto intro = new QLabel(map
        ? "Creates a trainer for this object: a new trainer ID, its entry in the .party file, and a battle script "
          "that this object will use. You can finish its team in the party editor afterwards. To use a trainer "
          "that already exists, pick its ID."
        : "Creates a new trainer ID and its entry in the .party file. You can finish its team in the party editor afterwards.", this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto form = new QFormLayout();
    this->edit_name = new QLineEdit(this);
    this->edit_name->setPlaceholderText("STEVEN");
    this->edit_name->setMaxLength(12);
    form->addRow("Name", this->edit_name);

    this->combo_id = new NoScrollComboBox(this);
    this->combo_id->setEditable(true);
    this->combo_id->addItems(this->existingIds);
    this->combo_id->setCurrentIndex(-1);
    this->combo_id->setCurrentText("TRAINER_");
    this->combo_id->setToolTip(Util::toHtmlParagraph("The trainer's constant. Type a new one to create a trainer, or pick an existing trainer."));
    form->addRow("Trainer ID", this->combo_id);

    this->label_status = new QLabel(this);
    this->label_status->setWordWrap(true);
    form->addRow(QString(), this->label_status);

    this->combo_class = new NoScrollComboBox(this);
    this->combo_class->setEditable(true);
    this->combo_class->addItems(data.trainerClasses);
    this->combo_class->setTextItem(data.trainerClasses.contains("TRAINER_CLASS_PKMN_TRAINER_1") ? QString("TRAINER_CLASS_PKMN_TRAINER_1") : data.trainerClasses.value(0));
    form->addRow("Class", this->combo_class);

    this->combo_pic = new NoScrollComboBox(this);
    this->combo_pic->setEditable(true);
    this->combo_pic->addItems(data.trainerPics);
    IconItemDelegate::install(this->combo_pic, [this](const QString &pic) { return this->project ? this->project->getTrainerPic(pic) : QPixmap(); }, QSize(48, 48));
    IconItemDelegate::showCurrentIcon(this->combo_pic, [this](const QString &pic) { return this->project ? this->project->getTrainerPic(pic) : QPixmap(); });
    // Guess the pic from the object's sprite, e.g. OBJ_EVENT_GFX_STEVEN -> TRAINER_PIC_STEVEN
    QString pic;
    if (objectGfx.startsWith("OBJ_EVENT_GFX_")) {
        QString guess = "TRAINER_PIC_" + objectGfx.mid(QString("OBJ_EVENT_GFX_").length());
        for (int i = 0; i < 3 && !data.trainerPics.contains(guess) && guess.contains('_'); i++) {
            if (data.trainerPics.contains(guess + "_M")) { guess += "_M"; break; }
            guess.truncate(guess.lastIndexOf('_'));
        }
        if (data.trainerPics.contains(guess)) pic = guess;
    }
    this->combo_pic->setTextItem(pic.isEmpty() ? data.trainerPics.value(0) : pic);
    form->addRow("Pic", this->combo_pic);

    // trainerproc rejects trainers with an empty team, so a new trainer starts with one Pokémon.
    auto monLayout = new QHBoxLayout();
    this->combo_species = new NoScrollComboBox(this);
    this->combo_species->setEditable(true);
    this->combo_species->addItems(project->speciesNames);
    this->combo_species->setCurrentIndex(-1);
    this->combo_species->lineEdit()->setPlaceholderText("SPECIES_...");
    IconItemDelegate::install(this->combo_species, [this](const QString &species) {
        return (this->project && !species.isEmpty()) ? this->project->getSpeciesIcon(species) : QPixmap(); }, QSize(32, 32));
    IconItemDelegate::showCurrentIcon(this->combo_species, [this](const QString &species) {
        return (this->project && !species.isEmpty()) ? this->project->getSpeciesIcon(species) : QPixmap(); });
    this->spin_level = new QSpinBox(this);
    this->spin_level->setRange(1, 100);
    this->spin_level->setValue(5);
    this->spin_level->setPrefix("Lv. ");
    monLayout->addWidget(this->combo_species, 1);
    monLayout->addWidget(this->spin_level);
    auto monLabel = new QLabel("First Pokémon", this);
    monLabel->setToolTip(Util::toHtmlParagraph("A trainer needs at least one Pokémon for the game to build. Add the rest of the team in the party editor."));
    form->addRow(monLabel, monLayout);
    connect(this->combo_species, &QComboBox::currentTextChanged, this, &NewTrainerDialog::updateStatus);

    if (this->partyFiles.length() > 1) {
        this->combo_file = new NoScrollComboBox(this);
        for (const QString &path : this->partyFiles)
            this->combo_file->addItem(QDir(project->root).relativeFilePath(path), path);
        this->combo_file->setToolTip(Util::toHtmlParagraph("The .party file to add the trainer to."));
        form->addRow("Party File", this->combo_file);
        connect(this->combo_file, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &NewTrainerDialog::updateStatus);
    }
    layout->addLayout(form);

    if (map) {
        this->group_script = new QGroupBox("Battle Script", this);
        auto scriptForm = new QFormLayout(this->group_script);
        this->edit_label = new QLineEdit(this);
        this->edit_label->setToolTip(Util::toHtmlParagraph(QString("Added to %1 and set as this object's script.")
                                                           .arg(QDir(project->root).relativeFilePath(map->getScriptsFilepath()))));
        scriptForm->addRow("Script", this->edit_label);
        const QString textTip = Util::toHtmlParagraph("Use \\n for a new line and \\p for a new text box.");
        this->edit_intro = new QLineEdit("Let's battle!", this);
        this->edit_intro->setToolTip(textTip);
        scriptForm->addRow("Intro Text", this->edit_intro);
        this->edit_defeat = new QLineEdit("I lost!", this);
        this->edit_defeat->setToolTip(textTip);
        scriptForm->addRow("Defeat Text", this->edit_defeat);
        this->edit_after = new QLineEdit("That was a good battle.", this);
        this->edit_after->setToolTip(Util::toHtmlParagraph("What the trainer says when talked to after being defeated. " + textTip));
        scriptForm->addRow("After Battle", this->edit_after);
        this->spin_sight = new QSpinBox(this);
        this->spin_sight->setRange(1, 15);
        this->spin_sight->setValue(currentSight > 0 ? currentSight : 3);
        this->spin_sight->setToolTip(Util::toHtmlParagraph("How many tiles away the trainer can spot the player."));
        scriptForm->addRow("Sight Range", this->spin_sight);
        layout->addWidget(this->group_script);
        connect(this->edit_label, &QLineEdit::textEdited, [this] { this->labelEdited = true; updateStatus(); });
    }

    this->buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(this->buttons, &QDialogButtonBox::accepted, this, &NewTrainerDialog::accept);
    connect(this->buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(this->buttons);

    connect(this->edit_name, &QLineEdit::textChanged, this, &NewTrainerDialog::updateSuggestions);
    connect(this->combo_id, &QComboBox::currentTextChanged, [this] { updateStatus(); });
    connect(this->combo_id->lineEdit(), &QLineEdit::textEdited, [this] { this->idEdited = true; });
    connect(this->combo_id, &QComboBox::activated, [this] { this->idEdited = true; updateStatus(); });
    updateSuggestions();
    this->edit_name->setFocus();
}

QString NewTrainerDialog::toConstantPart(const QString &text) {
    QString result = text.toUpper();
    result.replace(QRegularExpression("[^A-Z0-9]+"), "_");
    result.remove(QRegularExpression("^_+|_+$"));
    return result;
}

QString NewTrainerDialog::currentId() const {
    return this->combo_id->currentText().trimmed();
}

bool NewTrainerDialog::isExisting() const {
    return this->existingIds.contains(currentId());
}

QString NewTrainerDialog::partyFile() const {
    if (this->combo_file)
        return this->combo_file->currentData().toString();
    return this->partyFiles.value(0);
}

int NewTrainerDialog::sightRange() const {
    return this->spin_sight ? this->spin_sight->value() : 0;
}

// Fills in the ID and script label from the name until the user edits them.
void NewTrainerDialog::updateSuggestions() {
    const QString part = toConstantPart(this->edit_name->text());
    if (!this->idEdited) {
        QString id = "TRAINER_" + part;
        if (!part.isEmpty() && (this->existingIds.contains(id) || this->project->isConstantDefined(id))) {
            for (int n = 2; ; n++) {
                const QString candidate = QString("%1_%2").arg(id).arg(n);
                if (!this->existingIds.contains(candidate) && !this->project->isConstantDefined(candidate)) { id = candidate; break; }
            }
        }
        const QSignalBlocker blocker(this->combo_id);
        this->combo_id->setCurrentIndex(-1);
        this->combo_id->setCurrentText(id);
    }
    updateStatus();
}

void NewTrainerDialog::updateStatus() {
    const QString id = currentId();
    const bool existing = isExisting();
    this->edit_name->setEnabled(!existing);
    this->combo_class->setEnabled(!existing);
    this->combo_pic->setEnabled(!existing);
    this->combo_species->setEnabled(!existing);
    this->spin_level->setEnabled(!existing);
    if (this->combo_file) this->combo_file->setEnabled(!existing);

    if (this->edit_label && !this->labelEdited) {
        QString part = id.startsWith("TRAINER_") ? id.mid(QString("TRAINER_").length()) : id;
        this->edit_label->setText(part.isEmpty() ? QString() : QString("%1_EventScript_%2").arg(this->map->name()).arg(part));
    }

    QString status;
    bool ok = true;
    static const QRegularExpression validId("^TRAINER_[A-Z0-9_]+$");
    if (existing) {
        status = this->map ? QString("Uses the existing trainer %1. Only the battle script will be created.").arg(id)
                           : QString("%1 already exists.").arg(id);
        ok = this->map != nullptr;
    } else if (!validId.match(id).hasMatch() || id == "TRAINER_") {
        status = "Enter a name, or a trainer ID like TRAINER_STEVEN_CROSSGATE.";
        ok = false;
    } else if (this->project->isConstantDefined(id)) {
        status = QString("%1 is already defined, but isn't a trainer in the .party files.").arg(id);
        ok = false;
    } else {
        Project::NewTrainerId plan = this->project->planNewTrainerId(partyFile());
        if (!plan.error.isEmpty()) {
            status = plan.error;
            ok = false;
        } else {
            status = QString("New trainer number %1, added to %2").arg(plan.value).arg(QDir(this->project->root).relativeFilePath(plan.constantsFilepath));
            if (!plan.countDefine.isEmpty())
                status += QString(" (%1 goes up to %2)").arg(plan.countDefine).arg(plan.value + 1);
            status += ".";
        }
    }
    if (ok && !existing && !this->project->speciesNames.contains(this->combo_species->currentText().trimmed())) {
        status += " Choose its first Pokémon.";
        ok = false;
    }
    if (ok && this->edit_label && this->edit_label->text().trimmed().isEmpty()) {
        status += " Enter a script name.";
        ok = false;
    }
    this->label_status->setText(QString("<i>%1</i>").arg(status.toHtmlEscaped()));
    this->buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
    this->buttons->button(QDialogButtonBox::Ok)->setText(existing ? "Create Script" : (this->map ? "Create Trainer && Script" : "Create Trainer"));
}

void NewTrainerDialog::accept() {
    const QString id = currentId();
    QString error;
    if (!isExisting()) {
        Trainer trainer;
        trainer.id = id;
        const QString pic = this->combo_pic->currentText();
        QString name = this->edit_name->text().trimmed();
        if (name.isEmpty()) name = id.mid(QString("TRAINER_").length());
        trainer.header.append(qMakePair(QString("Name"), QString(name)));
        trainer.header.append(qMakePair(QString("Class"), QString(this->combo_class->currentText())));
        trainer.header.append(qMakePair(QString("Pic"), QString(pic)));
        trainer.header.append(qMakePair(QString("Gender"), QString(pic.endsWith("_F") || pic.contains("_F_") ? "Female" : "Male")));
        trainer.header.append(qMakePair(QString("Music"), QString(pic.endsWith("_F") || pic.contains("_F_") ? "Female" : "Male")));
        trainer.header.append(qMakePair(QString("Double Battle"), QString("No")));
        if (this->project->trainerEditorData.aiFlags.contains("AI_FLAG_BASIC_TRAINER"))
            trainer.header.append(qMakePair(QString("AI"), QString("Basic Trainer")));
        TrainerMon mon;
        mon.species = this->combo_species->currentText().trimmed();
        mon.level = QString::number(this->spin_level->value());
        mon.ivs = "0 HP / 0 Atk / 0 Def / 0 SpA / 0 SpD / 0 Spe"; // Matches the party editor's default
        trainer.party.append(mon);
        if (!this->project->addTrainer(partyFile(), trainer, &error)) {
            QMessageBox::critical(this, "Couldn't Add Trainer", error);
            return;
        }
    }
    if (this->map) {
        const QString label = this->edit_label->text().trimmed();
        if (!this->project->addTrainerBattleScript(this->map, label, id, this->edit_intro->text(),
                                                  this->edit_defeat->text(), this->edit_after->text(), &error)) {
            QMessageBox::critical(this, "Couldn't Add Script", isExisting() ? error
                : QString("%1 was added, but its battle script couldn't be: %2").arg(id).arg(error));
            if (isExisting()) return;
        } else {
            this->m_scriptLabel = label;
        }
    }
    this->m_trainerId = id;
    QDialog::accept();
}
