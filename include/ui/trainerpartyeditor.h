#pragma once
#ifndef TRAINERPARTYEDITOR_H
#define TRAINERPARTYEDITOR_H

#include "trainerparty.h"

#include <QDialog>
#include <QPointer>
#include <functional>

class Project;
class NoScrollComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QCheckBox;
class QWidget;

// Dialog for editing a trainer's settings and Pokémon team in the project's .party files.
class TrainerPartyEditor : public QDialog
{
    Q_OBJECT

public:
    explicit TrainerPartyEditor(Project *project, const QString &trainerId, QWidget *parent = nullptr);

    bool setTrainer(const QString &trainerId); // Returns false if the user cancelled because of unsaved changes

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QPointer<Project> project;
    QList<TrainerPartyFile> files;
    int currentFileIndex = -1;
    Trainer original;        // As loaded from the file
    QList<TrainerMon> party; // Working copy
    int currentMonIndex = -1;
    bool loading = false;
    // True while a field shows the game's default because it isn't set in the file.
    // Defaults are only written to the file once the user changes them.
    bool abilityIsDefault = false;
    bool natureIsDefault = false;
    bool movesAreDefault = false;

    // Trainer widgets
    NoScrollComboBox *combo_trainer;
    QLabel *label_file;
    QLabel *label_pic_preview;
    QLineEdit *edit_name;
    NoScrollComboBox *combo_class;
    NoScrollComboBox *combo_pic;
    NoScrollComboBox *combo_gender;
    NoScrollComboBox *combo_music;
    NoScrollComboBox *combo_double;
    NoScrollComboBox *combo_mugshot;
    QList<NoScrollComboBox*> combos_items;
    QListWidget *list_ai;
    QPlainTextEdit *edit_other_header;

    // Party widgets
    QListWidget *list_party;
    QPushButton *button_add;
    QPushButton *button_remove;
    QPushButton *button_up;
    QPushButton *button_down;
    QWidget *widget_mon;
    NoScrollComboBox *combo_species;
    QLineEdit *edit_nickname;
    NoScrollComboBox *combo_mon_gender;
    QSpinBox *spin_level;
    NoScrollComboBox *combo_item;
    NoScrollComboBox *combo_ability;
    NoScrollComboBox *combo_nature;
    NoScrollComboBox *combo_ball;
    QCheckBox *check_shiny;
    QList<NoScrollComboBox*> combos_moves;
    QList<QSpinBox*> spins_ivs;
    QList<QSpinBox*> spins_evs;

    QPushButton *button_save;

    void buildUi();
    QWidget *buildTrainerPanel();
    QWidget *buildPartyPanel();
    NoScrollComboBox *makeCombo(const QStringList &items, bool allowEmpty = true);

    void loadFiles();
    void loadTrainerUi();
    void loadMonUi(int index);
    void commitMonUi();
    Trainer buildTrainer();
    bool hasUnsavedChanges();
    bool maybeSave(); // Returns false if the user cancelled
    bool save();
    void refreshPartyList();
    void updateButtons();
    void selectMon(int index);
    void openInTextEditor();
    void refreshDefaults();
    void updatePicPreview();
    void addIcons(NoScrollComboBox *combo, const std::function<QPixmap(const QString&)> &loader, const QSize &listIconSize);
    void setDefaultStyle(NoScrollComboBox *combo, bool isDefault, const QString &defaultToolTip);
    QStringList speciesAbilities(const QString &species) const;
    QList<QPair<int, QString>> speciesLearnset(const QString &species) const;
    QStringList defaultMoves(const QString &species, int level) const;
    QString defaultAbilityToolTip(const QString &species) const;

    static QString normalize(const QString &raw, const QString &prefix, const QStringList &known);
    static QString keepOriginal(const QString &raw, const QString &chosen, const QString &prefix, const QStringList &known);
};

#endif // TRAINERPARTYEDITOR_H
