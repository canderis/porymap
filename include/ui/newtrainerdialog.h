#pragma once
#ifndef NEWTRAINERDIALOG_H
#define NEWTRAINERDIALOG_H

#include <QDialog>
#include <QPointer>

class Project;
class Map;
class NoScrollComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QGroupBox;
class QDialogButtonBox;

// Sets up a trainer in one step: a new trainer ID (#define + count), its block in the .party file,
// and, when opened for an object event, a trainerbattle script in the map's scripts file.
// Picking an existing trainer ID only creates the script.
class NewTrainerDialog : public QDialog
{
    Q_OBJECT

public:
    // Pass a map to also create a battle script for an object on it.
    NewTrainerDialog(Project *project, Map *map, const QString &objectGfx, int currentSight, QWidget *parent = nullptr);

    QString trainerId() const { return m_trainerId; }
    QString scriptLabel() const { return m_scriptLabel; }
    int sightRange() const;

    void accept() override;

private:
    QPointer<Project> project;
    Map *map;
    QStringList existingIds;
    QStringList partyFiles;
    bool idEdited = false;
    bool labelEdited = false;

    NoScrollComboBox *combo_id;
    QLabel *label_status;
    QLineEdit *edit_name;
    NoScrollComboBox *combo_class;
    NoScrollComboBox *combo_pic;
    NoScrollComboBox *combo_file = nullptr;
    NoScrollComboBox *combo_species;
    QSpinBox *spin_level;
    QGroupBox *group_script = nullptr;
    QLineEdit *edit_label = nullptr;
    QLineEdit *edit_intro = nullptr;
    QLineEdit *edit_defeat = nullptr;
    QLineEdit *edit_after = nullptr;
    QSpinBox *spin_sight = nullptr;
    QDialogButtonBox *buttons;

    QString m_trainerId;
    QString m_scriptLabel;

    QString currentId() const;
    bool isExisting() const;
    QString partyFile() const;
    void updateSuggestions();
    void updateStatus();
    static QString toConstantPart(const QString &text);
};

#endif // NEWTRAINERDIALOG_H
