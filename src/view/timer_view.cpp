#include "timer_view.h"

#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QVariant>
#include <QHeaderView>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QColor>
#include <QShortcut>
#include <QKeySequence>
#include <QButtonGroup>
#include <QDateTimeEdit>
#include <QSpinBox>
#include <QCheckBox>
#include <QSlider>
#include <QSignalBlocker>
#include <QAbstractItemView>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QDebug>
#include "../scheduled/scheduled_widget.h"
#include <QVBoxLayout>
#include <QLabel>
#include "trend_chart.h"

namespace
{
    QString format_hours(qint64 milliseconds)
    {
        return QString::number(
                   static_cast<double>(milliseconds) / 3'600'000.0,
                   'f', 1)
               + " h";
    }
}


Timer_View::Timer_View(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle("Productivity Timer");
    resize(480, 540);
    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);

    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    m_timer_label = new QLabel(central);
    m_timer_label->setObjectName("timerLabel");
    m_timer_label->setAlignment(Qt::AlignCenter);



    m_status_label = new QLabel("Ready", central);
    m_status_label->setObjectName("statusLabel");

    m_work_mode_button = new QPushButton("Work", central);
    m_break_mode_button = new QPushButton("Break", central);

    m_work_mode_button->setCheckable(true);
    m_break_mode_button->setCheckable(true);

    m_work_mode_button->setObjectName("modeButton");
    m_break_mode_button->setObjectName("modeButton");

    auto* mode_layout = new QHBoxLayout;
    mode_layout->addWidget(m_work_mode_button);
    mode_layout->addWidget(m_break_mode_button);

    layout->addLayout(mode_layout);

    connect(m_work_mode_button, &QPushButton::clicked,
            this, &Timer_View::work_mode_requested);

    connect(m_break_mode_button, &QPushButton::clicked,
            this, &Timer_View::break_mode_requested);



    m_duration_minus = new QPushButton("-20", central);
    m_duration_plus = new QPushButton("+20", central);
    m_duration_minus->setFocusPolicy(Qt::NoFocus);
    m_duration_plus->setFocusPolicy(Qt::NoFocus);
    m_duration_label = new QLabel("Length: 45 min", central);
    m_duration_label->setAlignment(Qt::AlignCenter);

    auto* duration_row = new QHBoxLayout;
    duration_row->addWidget(m_duration_minus);
    duration_row->addWidget(m_duration_label, 1);
    duration_row->addWidget(m_duration_plus);

    connect(m_duration_minus, &QPushButton::clicked, this,
            [this]() { emit duration_step_requested(-1); });
    connect(m_duration_plus, &QPushButton::clicked, this,
            [this]() { emit duration_step_requested(+1); });


    m_status_label->setAlignment(Qt::AlignCenter);

    m_start_button = new QPushButton("Start", central);
    m_start_button->setObjectName("startButton");
    m_pause_button = new QPushButton("Pause", central);
    m_reset_button = new QPushButton("Reset", central);

    auto* button_layout = new QHBoxLayout;
    button_layout->addWidget(m_start_button);
    button_layout->addWidget(m_pause_button);
    button_layout->addWidget(m_reset_button);

    layout->addWidget(m_timer_label);
    layout->addLayout(duration_row);

    layout->addWidget(m_status_label);

    m_current_task_label =
        new QLabel("Current task: none", central);
    m_current_task_label->setObjectName("currentTaskLabel");
    m_current_task_label->setWordWrap(true);
    m_current_task_label->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_current_task_label);

    layout->addLayout(button_layout);
    layout->addWidget(new QLabel("Task title", central));

    m_task_title = new QLineEdit(central);
    m_task_title->setPlaceholderText(
        "Example: Study programming");
    layout->addWidget(m_task_title);

    layout->addWidget(new QLabel("Super task", central));

    m_archetype_combo = new QComboBox(central);
    layout->addWidget(m_archetype_combo);

    m_save_task_button =
        new QPushButton("Save task", central);
    layout->addWidget(m_save_task_button);

    m_task_feedback_label = new QLabel(central);
    m_task_feedback_label->setWordWrap(true);
    layout->addWidget(m_task_feedback_label);

    clear_task_archetypes();

    connect(m_task_title, &QLineEdit::textChanged,
            this, [this](const QString&) {
                update_task_save_enabled();
            });

    connect(m_archetype_combo,
            &QComboBox::currentIndexChanged,
            this, [this](int) {
                update_task_save_enabled();
            });

    connect(m_save_task_button, &QPushButton::clicked,
            this, [this]() {
                const QString title =
                    m_task_title->text().trimmed();

                const QVariant selected_id =
                    m_archetype_combo->currentData();

                if (title.isEmpty()
                    || !selected_id.isValid()
                    || selected_id.isNull()) {
                    show_task_save_result(
                        false,
                        "Enter a title and select a super task.");
                    return;
                }

                bool id_ok = false;
                const qint64 archetype_id =
                    selected_id.toLongLong(&id_ok);

                if (!id_ok) {
                    show_task_save_result(
                        false,
                        "The selected super task has an invalid ID.");
                    return;
                }

                emit task_save_requested(archetype_id, title);
            });



    update_task_save_enabled();

    m_tabs = new QTabWidget(this);

    m_tabs->addTab(central, "Timer");
    m_tabs->addTab(build_data_page(), "Data");
    m_tabs->addTab(build_log_page(), "Log");

    m_scheduled_widget = new ScheduledWidget(this);
    connect(m_scheduled_widget,
        &ScheduledWidget::add_requested,
        this,
        &Timer_View::scheduled_add_requested);
    m_tabs->addTab(m_scheduled_widget, "Scheduled");
    connect(
    m_scheduled_widget,
    &ScheduledWidget::log_requested,
    this,
    &Timer_View::open_log_for_scheduled_task
    );

    connect(m_scheduled_widget,
        &ScheduledWidget::launch_requested,
        this,
        &Timer_View::scheduled_launch_requested);

    connect(m_scheduled_widget,
            &ScheduledWidget::delete_requested,
            this,
            &Timer_View::scheduled_delete_requested);


    m_tabs->addTab(build_settings_page(), "Settings");
    build_trends_page();

    setCentralWidget(m_tabs);

    auto* space_shortcut =
    new QShortcut(QKeySequence(Qt::Key_Space), this);

    connect(space_shortcut, &QShortcut::activated, this,
            [this]() {
                if (m_tabs->currentIndex() != 0) {
                    return;
                }
                if (m_pause_button->isEnabled()) {
                    emit pause_requested();
                } else if (m_start_button->isEnabled()) {
                    emit start_requested();
                }
            });

    connect(m_tabs, &QTabWidget::currentChanged,
            this, [this](int index) {
                if (index == 1) {
                    emit data_view_requested();
                }

                if (index == 5) {
                    emit trends_view_requested();
                }
            });

    set_controls(false, false, false);




    connect(m_start_button, &QPushButton::clicked,
            this, &Timer_View::start_requested);

    connect(m_pause_button, &QPushButton::clicked,
            this, &Timer_View::pause_requested);

    connect(m_reset_button, &QPushButton::clicked,
            this, &Timer_View::reset_requested);

    connect(m_task_title, &QLineEdit::returnPressed,
        this, [this]() {
            if (!m_task_title->text().trimmed().isEmpty()) {
                m_save_task_button->click();
            }
        });


    set_break_mode(false);


}



void Timer_View::set_break_mode(bool break_mode)
{


    m_is_break_mode = break_mode;

    {
        const QSignalBlocker work_blocker(m_work_mode_button);
        const QSignalBlocker break_blocker(m_break_mode_button);

        m_work_mode_button->setChecked(!break_mode);
        m_break_mode_button->setChecked(break_mode);
    }

    m_work_mode_button->setText("Focus");

    m_work_mode_button->setStyleSheet(
        break_mode
            ? QString{}
            : "QPushButton { background-color: #FF8A1F;"
              " color: #0F1B2D; border: 1px solid #FF8A1F;"
              " font-weight: 700; }");

    m_break_mode_button->setStyleSheet(
        break_mode
            ? "QPushButton { background-color: #FFFFFF;"
              " color: #0F1B2D; border: 1px solid #FFFFFF;"
              " font-weight: 700; }"
            : QString{});

    m_timer_label->setStyleSheet(
        break_mode ? "color: #FFFFFF;" : QString{});

    m_status_label->setText(
        break_mode ? "Break — Ready" : "Focus — Ready");

    if (break_mode) {

        m_saved_task_title = m_task_title->text();
        m_saved_archetype_id = m_archetype_combo->currentData();


        m_current_task_label->setText("BREAK");
        m_task_title->setText("BREAK");

        const QSignalBlocker combo_blocker(m_archetype_combo);
        m_archetype_combo->setCurrentIndex(
            m_archetype_combo->findText("BREAK"));

        m_task_title->setEnabled(false);
        m_archetype_combo->setEnabled(false);
        m_save_task_button->setEnabled(false);
    } else {

        m_task_title->setText(m_saved_task_title);

        const QSignalBlocker combo_blocker(m_archetype_combo);
        const int index =
            m_archetype_combo->findData(m_saved_archetype_id);

        if (index >= 0) {
            m_archetype_combo->setCurrentIndex(index);
        }

        m_current_task_label->setText("Current task: none");
    }

    update_task_save_enabled();
}



void Timer_View::set_remaining_time(qint64 remaining_ms)
{

    const qint64 milliseconds = qMax<qint64>(0, remaining_ms);
    const qint64 seconds =
        milliseconds / 1000 + (milliseconds % 1000 != 0);

    const qint64 minutes_part = seconds / 60;
    const qint64 seconds_part = seconds % 60;

    const QString text =
        QString("%1:%2")
            .arg(minutes_part, 2, 10, QChar('0'))
            .arg(seconds_part, 2, 10, QChar('0'));

    m_timer_label->setText(text);
}

void Timer_View::set_controls(bool running,
                             bool resumable,
                             bool finished)
{
    m_start_button->setEnabled(!running);
    m_pause_button->setEnabled(running);
    m_start_button->setText(resumable ? "Resume" : "Start");

    if (finished) {
        m_status_label->setText("Session complete!");
    } else if (running) {
        m_status_label->setText("Focusing");
    } else if (resumable) {
        m_status_label->setText("Paused");
    } else {
        m_status_label->setText("Ready");
    }
}

void Timer_View::clear_task_archetypes()
{
    m_archetype_combo->clear();
    m_archetype_combo->addItem("Select a super task...");
    m_archetype_combo->setCurrentIndex(0);

    if (m_log_archetype_combo) {
        m_log_archetype_combo->clear();
        m_log_archetype_combo->addItem("Select a super task...");
        m_log_archetype_combo->setCurrentIndex(0);
    }

    update_task_save_enabled();
}

void Timer_View::add_task_archetype(
    qint64 id,
    const QString& name)
{
    m_archetype_combo->addItem(
        name,
        QVariant::fromValue(id));

    if (m_log_archetype_combo) {
        m_log_archetype_combo->addItem(
            name,
            QVariant::fromValue(id));
    }

    update_task_save_enabled();
}

void Timer_View::update_task_save_enabled()
{
    const QVariant selected_id =
        m_archetype_combo->currentData();

    const bool valid_selection =
        selected_id.isValid() && !selected_id.isNull();

    const bool has_title =
        !m_task_title->text().trimmed().isEmpty();

    m_save_task_button->setEnabled(
        m_task_editable && valid_selection && has_title);
}
void Timer_View::show_task_save_result(
    bool success,
    const QString& message)
{
    m_task_feedback_label->setText(message);

    if (success) {
        m_task_title->clear();
        m_archetype_combo->setCurrentIndex(0);
    }

    update_task_save_enabled();
}

    void Timer_View::set_task_context(
    const QString& title,
    bool has_task,
    bool session_in_progress,
    bool pending_save)
{
    if (m_is_break_mode) {
        m_current_task_label->setText("BREAK");
    } else {
        m_current_task_label->setText(
            has_task
                ? QString("Current task: %1").arg(title)
                : QString("Current task: none"));
    }

    m_task_editable =
        !session_in_progress && !pending_save && !m_is_break_mode;

    m_task_title->setEnabled(m_task_editable);
    m_archetype_combo->setEnabled(m_task_editable);
    update_task_save_enabled();

    if (!has_task && !m_is_break_mode) {
        m_start_button->setEnabled(false);
    }

    m_reset_button->setEnabled(!pending_save);

    if (pending_save) {
        m_status_label->setText(
            "Timer finished — database save failed.");

        m_start_button->setText("Retry save");
        m_start_button->setEnabled(true);
        m_pause_button->setEnabled(false);
    }
}


QWidget* Timer_View::build_data_page()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(12);

    {
        using productivity_timer::TimeRange;

        struct RangeOption
        {
            const char* label;
            TimeRange range;
        };

        const RangeOption options[] = {
            {"Day", TimeRange::Day},
            {"Week", TimeRange::Week},
            {"Month", TimeRange::Month},
            {"Year", TimeRange::Year},
            {"All", TimeRange::All},
        };

        auto* range_row = new QHBoxLayout;
        auto* range_group = new QButtonGroup(page);
        range_group->setExclusive(true);

        for (const auto& option : options) {
            auto* button = new QPushButton(option.label, page);
            button->setObjectName("rangeButton");
            button->setCheckable(true);
            button->setFocusPolicy(Qt::NoFocus);
            button->setChecked(option.range == TimeRange::All);

            range_group->addButton(
                button, static_cast<int>(option.range));
            range_row->addWidget(button);
        }

        layout->addLayout(range_row);

        connect(range_group, &QButtonGroup::idClicked,
                this, [this](int id) {
                    emit time_range_changed(
                        static_cast<productivity_timer::TimeRange>(id));
                });
    }

    const auto add_stat = [&](const QString& caption,
                              QLabel*& value_label,
                              const QString& object_name) {
        auto* caption_label = new QLabel(caption, page);
        caption_label->setAlignment(Qt::AlignCenter);

        value_label = new QLabel(format_hours(0), page);
        value_label->setObjectName(object_name);
        value_label->setAlignment(Qt::AlignCenter);

        QFont font = value_label->font();
        font.setPointSize(font.pointSize() + 10);
        font.setBold(true);
        value_label->setFont(font);

        layout->addWidget(caption_label);
        layout->addWidget(value_label);
    };

    add_stat("Total hours (all super tasks)",
             m_total_hours_label, "totalHoursLabel");
    add_stat("Productive hours (hours x priority)",
             m_productive_hours_label, "productiveHoursLabel");

    layout->addWidget(new QLabel("By super task", page));

    m_usage_table = new QTableWidget(0, 3, page);
    m_usage_table->setHorizontalHeaderLabels(
        {"Super task", "Hours", "Productive"});
    m_usage_table->verticalHeader()->setVisible(false);
    m_usage_table->setEditTriggers(
        QAbstractItemView::NoEditTriggers);
    m_usage_table->setSelectionMode(
        QAbstractItemView::NoSelection);
    m_usage_table->horizontalHeader()->setSectionResizeMode(
        0, QHeaderView::Stretch);
    layout->addWidget(m_usage_table);

    m_data_status_label = new QLabel(page);
    m_data_status_label->setWordWrap(true);
    layout->addWidget(m_data_status_label);

    return page;
}

void Timer_View::set_usage_totals(qint64 total_focused_ms,
                                  qint64 total_weighted_ms)
{
    m_total_hours_label->setText(format_hours(total_focused_ms));
    m_productive_hours_label->setText(
        format_hours(total_weighted_ms));
    m_data_status_label->clear();
}

void Timer_View::clear_usage_rows()
{
    m_usage_table->setRowCount(0);
}

void Timer_View::add_usage_row(const QString& name,
                               qint64 focused_ms,
                               qint64 weighted_ms)
{
    const int row = m_usage_table->rowCount();
    m_usage_table->insertRow(row);

    m_usage_table->setItem(row, 0, new QTableWidgetItem(name));

    const auto make_number_item = [](qint64 ms) {
        auto* item = new QTableWidgetItem(format_hours(ms));
        item->setTextAlignment(
            Qt::AlignRight | Qt::AlignVCenter);
        return item;
    };

    m_usage_table->setItem(row, 1, make_number_item(focused_ms));
    m_usage_table->setItem(row, 2, make_number_item(weighted_ms));
    m_usage_table->item(row, 2)->setForeground(QColor("#FF8A1F"));
}

void Timer_View::set_usage_error(const QString& message)
{
    m_data_status_label->setText(message);
}


QWidget* Timer_View::build_log_page()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(12);

    layout->addWidget(new QLabel("Task title", page));
    m_log_title = new QLineEdit(page);
    m_log_title->setPlaceholderText("Example: Hill walk");
    layout->addWidget(m_log_title);

    layout->addWidget(new QLabel("Super task", page));
    m_log_archetype_combo = new QComboBox(page);
    m_log_archetype_combo->addItem("Select a super task...");
    layout->addWidget(m_log_archetype_combo);


    QDateTime default_start =
        QDateTime::currentDateTime().addSecs(-45 * 60);
    default_start.setTime(QTime(default_start.time().hour(),
                                default_start.time().minute()));

    layout->addWidget(new QLabel("Started at", page));
    m_log_start_edit = new QDateTimeEdit(default_start, page);
    m_log_start_edit->setDisplayFormat("yyyy-MM-dd  hh:mm");
    m_log_start_edit->setCalendarPopup(true);
    layout->addWidget(m_log_start_edit);

    layout->addWidget(new QLabel("Duration", page));
    m_log_duration_spin = new QSpinBox(page);
    m_log_duration_spin->setRange(1, 24 * 60);
    m_log_duration_spin->setValue(45);
    m_log_duration_spin->setSuffix(" min");
    layout->addWidget(m_log_duration_spin);

    m_log_button = new QPushButton("Log session", page);
    m_log_button->setObjectName("startButton");  // reuse orange style
    layout->addWidget(m_log_button);


    // Enter submits the form while the Log page is active.
    auto* enter_shortcut = new QShortcut(
        QKeySequence(Qt::Key_Return),
        page
    );

    enter_shortcut->setContext(Qt::WidgetWithChildrenShortcut);

    connect(enter_shortcut, &QShortcut::activated,
            m_log_button, &QPushButton::click);

    // Also support Enter on the numeric keypad.
    auto* keypad_enter_shortcut = new QShortcut(
        QKeySequence(Qt::Key_Enter),
        page
    );

    keypad_enter_shortcut->setContext(Qt::WidgetWithChildrenShortcut);

    connect(keypad_enter_shortcut, &QShortcut::activated,
            m_log_button, &QPushButton::click);

    m_log_feedback_label = new QLabel(page);
    m_log_feedback_label->setWordWrap(true);
    layout->addWidget(m_log_feedback_label);

    layout->addStretch();

    connect(m_log_title, &QLineEdit::textChanged,
            this, [this](const QString&) {
                update_log_enabled();
            });

    connect(m_log_archetype_combo,
            &QComboBox::currentIndexChanged,
            this, [this](int) {
                update_log_enabled();
            });

    connect(m_log_button, &QPushButton::clicked,
            this, [this]() {
                const QString title = m_log_title->text().trimmed();
                const QVariant selected_id =
                    m_log_archetype_combo->currentData();

                if (title.isEmpty()
                    || !selected_id.isValid()
                    || selected_id.isNull()) {
                    show_log_result(
                        false,
                        "Enter a title and select a super task.");
                    return;
                }

                bool id_ok = false;
                const qint64 archetype_id =
                    selected_id.toLongLong(&id_ok);

                if (!id_ok) {
                    show_log_result(
                        false,
                        "The selected super task has an invalid ID.");
                    return;
                }

                const int minutes = m_log_duration_spin->value();

                // Capture the current time at the moment the button is clicked.
                const QDateTime now = QDateTime::currentDateTime();

                // Calculate the session's end time using the live timestamp.
                const QDateTime started_at = m_log_start_edit->dateTime();
                const QDateTime ended_at = started_at.addSecs(minutes * 60);

                if (ended_at > now) {
                    show_log_result(
                        false,
                        "A logged session cannot end in the future.");
                    return;
                }

                emit manual_log_requested(
                    archetype_id,
                    title,
                    started_at,
                    minutes,
                    m_pending_scheduled_id,
                    m_pending_scheduled_recurring
                );
            });

    update_log_enabled();
    return page;
}

void Timer_View::update_log_enabled()
{
    const QVariant selected_id =
        m_log_archetype_combo->currentData();

    const bool valid_selection =
        selected_id.isValid() && !selected_id.isNull();

    const bool has_title =
        !m_log_title->text().trimmed().isEmpty();

    m_log_button->setEnabled(valid_selection && has_title);
}

void Timer_View::show_log_result(bool success,
                                 const QString& message)
{
    m_log_feedback_label->setText(message);

    if (success) {
        m_log_title->clear();
    }

    update_log_enabled();
}

void Timer_View::update_duration_buttons()
{
    m_duration_minus->setEnabled(m_duration_adjustable && m_can_decrease);
    m_duration_plus->setEnabled(m_duration_adjustable && m_can_increase);
}

void Timer_View::set_duration_minutes(int minutes, bool can_decrease, bool can_increase)
{
    m_duration_label->setText(QString("Length: %1 min").arg(minutes));
    m_can_decrease = can_decrease;
    m_can_increase = can_increase;
    update_duration_buttons();
}

productivity_timer::SoundSettings Timer_View::current_sound_settings() const
{
    productivity_timer::SoundSettings s;
    s.done_enabled = m_done_enabled->isChecked();
    s.done_volume = m_done_volume->value();
    s.click_enabled = m_click_enabled->isChecked();
    s.click_volume = m_click_volume->value();
    return s;
}

void Timer_View::set_sound_settings(const productivity_timer::SoundSettings& s)
{
    const QSignalBlocker b1(m_done_enabled);
    const QSignalBlocker b2(m_done_volume);
    const QSignalBlocker b3(m_click_enabled);
    const QSignalBlocker b4(m_click_volume);
    m_done_enabled->setChecked(s.done_enabled);
    m_done_volume->setValue(s.done_volume);
    m_click_enabled->setChecked(s.click_enabled);
    m_click_volume->setValue(s.click_volume);
}

QWidget* Timer_View::build_settings_page()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(12);

    layout->addWidget(new QLabel("Sounds", page));

    const auto add_sound_row = [&](const QString& title,
                                   productivity_timer::SoundKind kind,
                                   QCheckBox*& enabled,
                                   QSlider*& volume) {
        enabled = new QCheckBox(title, page);
        layout->addWidget(enabled);

        volume = new QSlider(Qt::Horizontal, page);
        volume->setRange(0, 100);

        auto* test = new QPushButton("Test", page);
        test->setFocusPolicy(Qt::NoFocus);

        auto* row = new QHBoxLayout;
        row->addWidget(volume, 1);
        row->addWidget(test);
        layout->addLayout(row);

        connect(test, &QPushButton::clicked, this,
                [this, kind]() { emit sound_test_requested(kind); });
    };

    add_sound_row("Session finished chime",
                  productivity_timer::SoundKind::Done,
                  m_done_enabled, m_done_volume);
    add_sound_row("Log saved click",
                  productivity_timer::SoundKind::Click,
                  m_click_enabled, m_click_volume);

    const auto notify = [this]() {
        emit sound_settings_changed(current_sound_settings());
    };
    connect(m_done_enabled, &QCheckBox::toggled, this, notify);
    connect(m_done_volume, &QSlider::valueChanged, this, notify);
    connect(m_click_enabled, &QCheckBox::toggled, this, notify);
    connect(m_click_volume, &QSlider::valueChanged, this, notify);

    build_category_settings(layout, page);

    layout->addStretch();
    return page;
}


void Timer_View::show_calendar_sessions(
    const QDate& day,
    const QList<productivity_timer::SessionEntry>& sessions)
{
    m_session_timeline->set_day(day);
    m_session_timeline->set_sessions(sessions);
}



void Timer_View::build_category_settings(
    QVBoxLayout* layout,
    QWidget* parent)
{
    auto* category_group =
        new QGroupBox("Database Categories", parent);

    auto* category_layout =
        new QVBoxLayout(category_group);

    m_category_table = new QTableWidget(category_group);
    m_category_table->setColumnCount(2);
    m_category_table->setHorizontalHeaderLabels(
        {"Category", "Status"});

    m_category_table->setSelectionBehavior(
        QAbstractItemView::SelectRows);
    m_category_table->setSelectionMode(
        QAbstractItemView::SingleSelection);
    m_category_table->setEditTriggers(
        QAbstractItemView::NoEditTriggers);

    m_category_table->horizontalHeader()
        ->setSectionResizeMode(0, QHeaderView::Stretch);
    m_category_table->horizontalHeader()
        ->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    category_layout->addWidget(m_category_table);

    m_category_name_input =
        new QLineEdit(category_group);
    m_category_name_input->setPlaceholderText(
        "Category name");

    m_add_category_button =
        new QPushButton("Add Category", category_group);

    m_archive_category_button =
       new QPushButton("Toggle Archive", category_group);

    connect(m_archive_category_button, &QPushButton::clicked,
        this, [this]() {
    const int row = m_category_table->currentRow();

    if (row < 0) {
        emit category_archive_requested(-1);
        return;
    }

    const auto* item = m_category_table->item(row, 0);

    if (!item) {
        return;
    }

    const qint64 id =
        item->data(Qt::UserRole).toLongLong();

    emit category_archive_requested(id);
    });

    connect(m_add_category_button, &QPushButton::clicked,
        this, [this]() {
    emit category_add_requested(
        m_category_name_input->text().trimmed());
    });





    auto* input_layout = new QHBoxLayout;
    input_layout->addWidget(m_category_name_input, 1);
    input_layout->addWidget(m_add_category_button);

    category_layout->addLayout(input_layout);

    m_rename_category_button =
        new QPushButton("Rename Selected", category_group);

    connect(m_rename_category_button, &QPushButton::clicked,
        this, [this]() {
        const int row = m_category_table->currentRow();

        if (row < 0) {
            emit category_rename_requested(-1, QString{});
            return;
        }

        const auto* item = m_category_table->item(row, 0);
        if (!item) {
            return;
        }

        const qint64 id = item->data(Qt::UserRole).toLongLong();
        const QString old_name = item->text();

        emit category_rename_requested(id, old_name);
    });





    m_delete_category_button =
    new QPushButton("Delete Category", category_group);

    connect(m_delete_category_button, &QPushButton::clicked,
        this, [this]() {
            const int row = m_category_table->currentRow();

            if (row < 0) {
                return;
            }

            const auto* item = m_category_table->item(row, 0);
            if (!item) {
                return;
            }

            const qint64 id =
                item->data(Qt::UserRole).toLongLong();

            emit category_delete_requested(id);
        });

    auto* action_layout = new QHBoxLayout;
    action_layout->addWidget(m_rename_category_button);
    action_layout->addWidget(m_archive_category_button);
    action_layout->addWidget(m_delete_category_button);
    category_layout->addLayout(action_layout);

    layout->addWidget(category_group);
}

void Timer_View::add_category_row(
    qint64 id,
    const QString& name,
    bool archived)
{
    const int row = m_category_table->rowCount();
    m_category_table->insertRow(row);

    auto* name_item = new QTableWidgetItem(name);
    name_item->setData(Qt::UserRole, id);

    auto* status_item = new QTableWidgetItem(
        archived ? "Archived" : "Active");

    m_category_table->setItem(row, 0, name_item);
    m_category_table->setItem(row, 1, status_item);
}

void Timer_View::clear_category_rows()
{
    m_category_table->setRowCount(0);
}

void Timer_View::set_scheduled_tasks(
    const QList<ScheduledTask>& tasks)
{
    m_scheduled_widget->set_tasks(tasks);
}

void Timer_View::set_scheduled_archetypes(
    const QList<productivity_timer::TaskArchetype>& archetypes)
{
    m_scheduled_widget->set_archetypes(archetypes);
}

void Timer_View::open_log_for_scheduled_task(
    const ScheduledTask& task)
{

    m_pending_scheduled_id = task.id;
    m_pending_scheduled_recurring = task.recurring;
    const int index = m_log_archetype_combo->findData(
        QVariant::fromValue(task.archetype_id)
    );

    if (index < 0)
    {
        show_log_result(
            false,
            "The scheduled activity's super task is unavailable."
        );
        return;
    }

    m_log_title->setText(task.title);
    m_log_archetype_combo->setCurrentIndex(index);

    m_tabs->setCurrentIndex(2);
}

void Timer_View::build_trends_page()
{
    QWidget* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    auto* heading = new QLabel("Productivity Trends", page);
    heading->setStyleSheet(
        "font-size: 20px;"
        "font-weight: bold;"
    );

    m_trend_description = new QLabel(
        "Focused time over the last 7 days.",
        page
    );

    m_trend_chart = new productivity_timer::TrendChart(page);


    // Range selection buttons
    auto* button_layout = new QHBoxLayout();

    m_trend_range_group = new QButtonGroup(this);
    m_trend_range_group->setExclusive(true);

    m_trend_7_days_button = new QPushButton("7 Days", page);
    m_trend_4_weeks_button = new QPushButton("4 Weeks", page);
    m_trend_4_months_button = new QPushButton("4 Months", page);
    m_trend_12_months_button = new QPushButton("12 Months", page);

    m_trend_7_days_button->setCheckable(true);
    m_trend_4_weeks_button->setCheckable(true);
    m_trend_12_months_button->setCheckable(true);
    m_trend_7_days_button->setChecked(true);
    m_trend_4_months_button->setCheckable(true);
    m_trend_range_group->addButton(m_trend_7_days_button);
    m_trend_range_group->addButton(m_trend_4_weeks_button);
    m_trend_range_group->addButton(m_trend_4_months_button);
    m_trend_range_group->addButton(m_trend_12_months_button);

    m_trend_7_days_button->setChecked(true);

    button_layout->addStretch();
    button_layout->addWidget(m_trend_7_days_button);
    button_layout->addWidget(m_trend_4_weeks_button);
    button_layout->addWidget(m_trend_4_months_button);
    button_layout->addWidget(m_trend_12_months_button);
    button_layout->addStretch();


    connect(m_trend_7_days_button, &QPushButton::clicked,
            this, [this]() {
        m_trend_description->setText(
            "Focused time over the last 7 days."
        );

        emit trend_range_changed(TrendRange::Days7);
    });

    connect(m_trend_4_weeks_button, &QPushButton::clicked,
            this, [this]() {
        m_trend_description->setText(
            "Focused time over the last 4 weeks."
        );

        emit trend_range_changed(TrendRange::Weeks4);
    });

    connect(m_trend_4_months_button, &QPushButton::clicked,
        this, [this]() {
    m_trend_description->setText(
        "Focused time over the last 4 months."
    );

    emit trend_range_changed(TrendRange::Months4);
    });

    connect(m_trend_12_months_button, &QPushButton::clicked,
            this, [this]() {
        m_trend_description->setText(
            "Focused time over the last 12 months."
        );

        emit trend_range_changed(TrendRange::Months12);
    });


    layout->addWidget(heading);
    layout->addWidget(m_trend_description);
    layout->addWidget(m_trend_chart, 1);
    layout->addLayout(button_layout);

    m_tabs->addTab(page, "Trends");
}

void Timer_View::set_trend_points(
    const QList<productivity_timer::TrendPoint>& points
)
{
    if (m_trend_chart)
    {
        m_trend_chart->set_points(points);
    }
}

void Timer_View::set_task_title(const QString& title)
{
    m_task_title->setText(title);
    update_task_save_enabled();
}

void Timer_View::remove_task_archetype(qint64 id)
{
    const int timer_index =
        m_archetype_combo->findData(QVariant::fromValue(id));

    if (timer_index >= 0) {
        m_archetype_combo->removeItem(timer_index);
    }

    if (m_log_archetype_combo) {
        const int log_index =
            m_log_archetype_combo->findData(QVariant::fromValue(id));

        if (log_index >= 0) {
            m_log_archetype_combo->removeItem(log_index);
        }
    }

    update_task_save_enabled();
}