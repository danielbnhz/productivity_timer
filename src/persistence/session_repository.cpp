#include "session_repository.h"

#include <QDir>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QStringList>
#include <QUuid>
#include <QVariant>
#include <QDateTime>
#include <QDate>


namespace productivity_timer
{

SessionRepository::SessionRepository()
    : m_connection_name(
          "sessions-" +
          QUuid::createUuid().toString(QUuid::WithoutBraces))
{
}

SessionRepository::~SessionRepository()
{
    if (QSqlDatabase::contains(m_connection_name)) {
        {
            auto db =
                QSqlDatabase::database(m_connection_name, false);
            db.close();
        }

        QSqlDatabase::removeDatabase(m_connection_name);
    }
}

bool SessionRepository::initialize()
{
    m_last_error.clear();

    const QString directory =
        QStandardPaths::writableLocation(
            QStandardPaths::AppLocalDataLocation);

    if (directory.isEmpty()) {
        m_last_error =
            "Could not determine the application data directory.";
        return false;
    }

    if (!QDir().mkpath(directory)) {
        m_last_error =
            "Could not create application data directory: "
            + directory;
        return false;
    }

     m_database_path =
        QDir(directory).filePath("productivity-v1.sqlite");

    auto db = QSqlDatabase::contains(m_connection_name)
        ? QSqlDatabase::database(m_connection_name, false)
        : QSqlDatabase::addDatabase(
              "QSQLITE", m_connection_name);

    db.setDatabaseName(m_database_path);

    if (!db.open()) {
        m_last_error = db.lastError().text();
        return false;
    }

     {
        QSqlQuery query(db);

        if (!query.exec("PRAGMA foreign_keys = ON")) {
            m_last_error = query.lastError().text();
            return false;
        }

        if (!query.exec("PRAGMA foreign_keys")) {
            m_last_error = query.lastError().text();
            return false;
        }

        if (!query.next() || query.value(0).toInt() != 1) {
            m_last_error =
                "SQLite foreign-key enforcement is unavailable.";
            return false;
        }
    }

    const QStringList statements {
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS task_archetypes (
                id INTEGER PRIMARY KEY,
                name TEXT NOT NULL UNIQUE,
                default_priority INTEGER NOT NULL DEFAULT 1
                    CHECK (default_priority BETWEEN 0 AND 4),
                archived INTEGER NOT NULL DEFAULT 0
                    CHECK (archived IN (0, 1))
            )
        )SQL"),

        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS tasks (
                id INTEGER PRIMARY KEY,
                archetype_id INTEGER NOT NULL,
                title TEXT NOT NULL,
                priority_override INTEGER
                    CHECK (
                        priority_override IS NULL
                        OR priority_override BETWEEN 0 AND 4
                    ),
                scheduled_at_utc TEXT,
                status TEXT NOT NULL DEFAULT 'active'
                    CHECK (
                        status IN (
                            'active',
                            'completed',
                            'archived'
                        )
                    ),
                created_at_utc TEXT NOT NULL,
                completed_at_utc TEXT,


                FOREIGN KEY (archetype_id)
                    REFERENCES task_archetypes(id)
                    ON DELETE RESTRICT
            )
        )SQL"),

        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS sessions (
                id INTEGER PRIMARY KEY,
                task_id INTEGER NOT NULL,
                started_at_utc TEXT NOT NULL,
                ended_at_utc TEXT NOT NULL,
                planned_duration_ms INTEGER NOT NULL
                    CHECK (planned_duration_ms > 0),
                focused_duration_ms INTEGER NOT NULL
                    CHECK (focused_duration_ms >= 0),
                effective_priority_snapshot INTEGER NOT NULL
                    CHECK (
                        effective_priority_snapshot
                        BETWEEN 0 AND 4
                    ),

                FOREIGN KEY (task_id)
                    REFERENCES tasks(id)
                    ON DELETE RESTRICT
            )
        )SQL")
    };

    if (!db.transaction()) {
        m_last_error = db.lastError().text();
        return false;
    }

    for (const QString& sql : statements) {
        QSqlQuery query(db);

        if (!query.exec(sql)) {
            m_last_error = query.lastError().text();
            query.finish();
            db.rollback();
            return false;
        }
    }

    if (!db.commit()) {
        m_last_error = db.lastError().text();
        db.rollback();
        return false;
    }

    return true;
}
    bool SessionRepository::ensure_starter_archetypes()
{
    m_last_error.clear();

    if (!database_is_ready()) {
        return false;
    }

    auto db =
        QSqlDatabase::database(m_connection_name, false);

    if (!db.transaction()) {
        m_last_error = db.lastError().text();
        return false;
    }

    QSqlQuery query(db);

    if (!query.exec(
            "SELECT COUNT(*) FROM task_archetypes")) {
        m_last_error = query.lastError().text();
        db.rollback();
        return false;
            }

    if (!query.next()) {
        m_last_error = "Could not count task categories.";
        db.rollback();
        return false;
    }

    const bool is_empty = query.value(0).toLongLong() == 0;
    query.finish();

    if (is_empty) {
        if (!query.exec(R"SQL(
            INSERT INTO task_archetypes (name, default_priority)
            VALUES
                ('Programming', 2),
                ('Music', 1),
                ('Exercise', 2),
                ('Botany/Game', 1)
        )SQL")) {
            m_last_error = query.lastError().text();
            db.rollback();
            return false;
        }
    }

    if (!db.commit()) {
        m_last_error = db.lastError().text();
        db.rollback();
        return false;
    }

    return true;
}
qint64 SessionRepository::session_count()
{
    m_last_error.clear();

    if (!QSqlDatabase::contains(m_connection_name)) {
        m_last_error = "Database has not been initialized.";
        return -1;
    }

    auto db =
        QSqlDatabase::database(m_connection_name, false);

    if (!db.isOpen()) {
        m_last_error = "Database connection is not open.";
        return -1;
    }

    QSqlQuery query(db);

    if (!query.exec("SELECT COUNT(*) FROM sessions")) {
        m_last_error = query.lastError().text();
        return -1;
    }

    if (!query.next()) {
        m_last_error =
            "Session count query returned no result.";
        return -1;
    }

    return query.value(0).toLongLong();
}

QString SessionRepository::database_path() const
{
    return m_database_path;
}

QString SessionRepository::last_error() const
{
    return m_last_error;
}
    bool SessionRepository::database_is_ready()

{
    if (!QSqlDatabase::contains(m_connection_name)) {
        m_last_error = "Database has not been initialized.";
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    if (!db.isOpen()) {
        m_last_error = "Database connection is not open.";
        return false;
    }

    return true;
}
    bool SessionRepository::load_active_archetypes(
        QList<TaskArchetype>& result)
    {
    m_last_error.clear();
    result.clear();

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.exec(
            "SELECT id, name , archived, default_priority "
            "FROM task_archetypes "
            "WHERE archived = 0 "
            "ORDER BY name COLLATE NOCASE, id")) {
        m_last_error = query.lastError().text();
        return false;
            }

    while (query.next()) {
        result.append(TaskArchetype{
            query.value(0).toLongLong(),
            query.value(1).toString(),
            query.value(2).toInt() != 0,
            query.value(3).toInt()
        });
    }

    if (query.lastError().isValid()) {
        m_last_error = query.lastError().text();
        result.clear();
        return false;
    }

    return true;
    }
    qint64 SessionRepository::create_archetype(
        const QString& name,
        Priority default_priority)
    {
    m_last_error.clear();

    const QString clean_name = name.trimmed();
    const int priority = static_cast<int>(default_priority);

    if (clean_name.isEmpty()) {
        m_last_error = "Archetype name cannot be empty.";
        return -1;
    }

    if (priority < 0 || priority > 4) {
        m_last_error = "Priority must be between 0 and 4.";
        return -1;
    }

    if (!database_is_ready()) {
        return -1;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.prepare(
            "INSERT INTO task_archetypes "
            "(name, default_priority) "
            "VALUES (:name, :priority)")) {
        m_last_error = query.lastError().text();
        return -1;
            }

    query.bindValue(":name", clean_name);
    query.bindValue(":priority", priority);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return -1;
    }

    return query.lastInsertId().toLongLong();
    }




    qint64 SessionRepository::create_task(
    qint64 archetype_id,
    const QString& title)
    {
    m_last_error.clear();

    const QString clean_title = title.trimmed();

    if (clean_title.isEmpty()) {
        m_last_error = "Task title cannot be empty.";
        return -1;
    }

    if (!database_is_ready()) {
        return -1;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.prepare(R"SQL(
        INSERT INTO tasks (
            archetype_id,
            title,
            created_at_utc
        )
        SELECT id, :title, :created_at
        FROM task_archetypes
        WHERE id = :archetype_id
          AND archived = 0
    )SQL")) {
        m_last_error = query.lastError().text();
        return -1;
        }

    query.bindValue(":archetype_id", archetype_id);
    query.bindValue(":title", clean_title);
    query.bindValue(
        ":created_at",
        QDateTime::currentDateTimeUtc().toString(
            Qt::ISODateWithMs));

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return -1;
    }

    if (query.numRowsAffected() != 1) {
        m_last_error =
            "Select an existing, nonarchived super task.";
        return -1;
    }

    return query.lastInsertId().toLongLong();
    }
    bool SessionRepository::task_priority(
    qint64 task_id,
    int& priority)
    {
    m_last_error.clear();

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.prepare(R"SQL(
        SELECT COALESCE(
            t.priority_override,
            a.default_priority
        )
        FROM tasks AS t
        JOIN task_archetypes AS a
            ON a.id = t.archetype_id
        WHERE t.id = :task_id
          AND t.status = 'active'
          AND a.archived = 0
    )SQL")) {
        m_last_error = query.lastError().text();
        return false;
    }

    query.bindValue(":task_id", task_id);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return false;
    }

    if (!query.next()) {
        m_last_error =
            "The task is unavailable or is no longer active.";
        return false;
    }

    priority = query.value(0).toInt();

    if (priority < 0 || priority > 4) {
        m_last_error = "The task has an invalid priority.";
        return false;
    }

    return true;
    }
    bool SessionRepository::complete_task_session(
    qint64 task_id,
    const QDateTime& started_at,
    const QDateTime& ended_at,
    qint64 planned_duration_ms,
    qint64 focused_duration_ms,
    int priority_snapshot)
    {
    m_last_error.clear();

    if (!started_at.isValid()
        || !ended_at.isValid()
        || planned_duration_ms <= 0
        || focused_duration_ms < 0
        || focused_duration_ms > planned_duration_ms
        || priority_snapshot < 0
        || priority_snapshot > 4) {
        m_last_error = "Invalid session data.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    auto db =
        QSqlDatabase::database(m_connection_name, false);

    if (!db.transaction()) {
        m_last_error = db.lastError().text();
        return false;
    }

    const QString start_text =
        started_at.toUTC().toString(Qt::ISODateWithMs);

    const QString end_text =
        ended_at.toUTC().toString(Qt::ISODateWithMs);

    const auto fail = [&db, this](const QString& error) {
        m_last_error = error;

        if (!db.rollback()) {
            m_last_error +=
                "\nRollback failed: " + db.lastError().text();
        }

        return false;
    };

    {
        QSqlQuery query(db);

        if (!query.prepare(R"SQL(
            UPDATE tasks
            SET status = 'completed',
                completed_at_utc = :ended_at
            WHERE id = :task_id
              AND status = 'active'
        )SQL")) {
            return fail(query.lastError().text());
        }

        query.bindValue(":task_id", task_id);
        query.bindValue(":ended_at", end_text);

        if (!query.exec()) {
            return fail(query.lastError().text());
        }

        if (query.numRowsAffected() != 1) {
            return fail(
                "Task is missing or is already completed.");
        }
    }

    {
        QSqlQuery query(db);

        if (!query.prepare(R"SQL(
            INSERT INTO sessions (
                task_id,
                started_at_utc,
                ended_at_utc,
                planned_duration_ms,
                focused_duration_ms,
                effective_priority_snapshot
            )
            VALUES (
                :task_id,
                :started_at,
                :ended_at,
                :planned_ms,
                :focused_ms,
                :priority
            )
        )SQL")) {
            return fail(query.lastError().text());
        }

        query.bindValue(":task_id", task_id);
        query.bindValue(":started_at", start_text);
        query.bindValue(":ended_at", end_text);
        query.bindValue(":planned_ms", planned_duration_ms);
        query.bindValue(":focused_ms", focused_duration_ms);
        query.bindValue(":priority", priority_snapshot);

        if (!query.exec()) {
            return fail(query.lastError().text());
        }
    }

    if (!db.commit()) {
        return fail(db.lastError().text());
    }

    return true;
    }
bool SessionRepository::log_manual_session(
    qint64 archetype_id,
    const QString& title,
    const QDateTime& started_at,
    qint64 duration_ms)
{
    m_last_error.clear();

    const QString clean_title = title.trimmed();

    if (clean_title.isEmpty()) {
        m_last_error = "Task title cannot be empty.";
        return false;
    }

    if (!started_at.isValid() || duration_ms <= 0) {
        m_last_error = "Invalid session data.";
        return false;
    }

    const QDateTime ended_at = started_at.addMSecs(duration_ms);

    if (ended_at > QDateTime::currentDateTimeUtc()) {
        m_last_error = "A logged session cannot end in the future.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    auto db =
        QSqlDatabase::database(m_connection_name, false);

    if (!db.transaction()) {
        m_last_error = db.lastError().text();
        return false;
    }

    const QString start_text =
        started_at.toUTC().toString(Qt::ISODateWithMs);

    const QString end_text =
        ended_at.toUTC().toString(Qt::ISODateWithMs);

    const auto fail = [&db, this](const QString& error) {
        m_last_error = error;

        if (!db.rollback()) {
            m_last_error +=
                "\nRollback failed: " + db.lastError().text();
        }

        return false;
    };

    int priority = 0;

    {
        QSqlQuery query(db);

        if (!query.prepare(R"SQL(
            SELECT default_priority
            FROM task_archetypes
            WHERE id = :archetype_id
              AND archived = 0
        )SQL")) {
            return fail(query.lastError().text());
        }

        query.bindValue(":archetype_id", archetype_id);

        if (!query.exec()) {
            return fail(query.lastError().text());
        }

        if (!query.next()) {
            return fail(
                "Select an existing, nonarchived super task.");
        }

        priority = query.value(0).toInt();
    }

    qint64 task_id = -1;

    {
        QSqlQuery query(db);

        if (!query.prepare(R"SQL(
            INSERT INTO tasks (
                archetype_id,
                title,
                status,
                created_at_utc,
                completed_at_utc
            )
            VALUES (
                :archetype_id,
                :title,
                'completed',
                :created_at,
                :completed_at
            )
        )SQL")) {
            return fail(query.lastError().text());
        }

        query.bindValue(":archetype_id", archetype_id);
        query.bindValue(":title", clean_title);
        query.bindValue(":created_at", start_text);
        query.bindValue(":completed_at", end_text);

        if (!query.exec()) {
            return fail(query.lastError().text());
        }

        task_id = query.lastInsertId().toLongLong();
    }

    {
        QSqlQuery query(db);

        if (!query.prepare(R"SQL(
            INSERT INTO sessions (
                task_id,
                started_at_utc,
                ended_at_utc,
                planned_duration_ms,
                focused_duration_ms,
                effective_priority_snapshot
            )
            VALUES (
                :task_id,
                :started_at,
                :ended_at,
                :duration_ms,
                :duration_ms,
                :priority
            )
        )SQL")) {
            return fail(query.lastError().text());
        }

        query.bindValue(":task_id", task_id);
        query.bindValue(":started_at", start_text);
        query.bindValue(":ended_at", end_text);
        query.bindValue(":duration_ms", duration_ms);
        query.bindValue(":priority", priority);

        if (!query.exec()) {
            return fail(query.lastError().text());
        }
    }

    if (!db.commit()) {
        return fail(db.lastError().text());
    }

    return true;
}
    
namespace
{

QString range_start_text(TimeRange range)
{
    static const QString all_time =
        QStringLiteral("0000-01-01T00:00:00.000Z");

    const QDate today = QDate::currentDate();
    QDate start;

    switch (range) {
    case TimeRange::Day:
        start = today;
        break;
    case TimeRange::Week:

        start = today.addDays(1 - today.dayOfWeek());
        break;
    case TimeRange::Month:
        start = QDate(today.year(), today.month(), 1);
        break;
    case TimeRange::Year:
        start = QDate(today.year(), 1, 1);
        break;
    case TimeRange::All:
        return all_time;
    }

    return start.startOfDay().toUTC().toString(Qt::ISODateWithMs);
}
}



bool SessionRepository::load_usage_summary(UsageSummary& result,
                                           TimeRange range)
{
    m_last_error.clear();
    result = UsageSummary{};

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    const QString start_text = range_start_text(range);

    {
        QSqlQuery query(db);

        if (!query.prepare(R"SQL(
            SELECT
                COALESCE(SUM(focused_duration_ms), 0),
                COALESCE(SUM(
                    focused_duration_ms
                    * effective_priority_snapshot
                ), 0)
                FROM sessions AS s
                JOIN tasks AS t
                    ON t.id = s.task_id
                JOIN task_archetypes AS a
                    ON a.id = t.archetype_id
                WHERE s.ended_at_utc >= :start
                  AND a.archived = 0
        )SQL")) {
            m_last_error = query.lastError().text();
            return false;
        }

        query.bindValue(":start", start_text);

        if (!query.exec()) {
            m_last_error = query.lastError().text();
            return false;
        }

        if (!query.next()) {
            m_last_error = "Usage totals query returned no result.";
            return false;
        }

        result.total_focused_ms = query.value(0).toLongLong();
        result.total_weighted_ms = query.value(1).toLongLong();
    }

    {
        QSqlQuery query(db);


        if (!query.prepare(R"SQL(
            SELECT
                a.name,
                COALESCE(SUM(s.focused_duration_ms), 0),
                COALESCE(SUM(
                    s.focused_duration_ms
                    * s.effective_priority_snapshot
                ), 0)
            FROM task_archetypes AS a
            LEFT JOIN tasks AS t
                ON t.archetype_id = a.id
            LEFT JOIN sessions AS s
                ON s.task_id = t.id
               AND s.ended_at_utc >= :start
            WHERE a.archived = 0
            GROUP BY a.id, a.name
            ORDER BY 2 DESC, a.name COLLATE NOCASE

        )SQL")) {
            m_last_error = query.lastError().text();
            result = UsageSummary{};
            return false;
        }

        query.bindValue(":start", start_text);

        if (!query.exec()) {
            m_last_error = query.lastError().text();
            result = UsageSummary{};
            return false;
        }

        while (query.next()) {
            result.by_archetype.append(ArchetypeUsage{
                query.value(0).toString(),
                query.value(1).toLongLong(),
                query.value(2).toLongLong()
            });
        }

        if (query.lastError().isValid()) {
            m_last_error = query.lastError().text();
            result = UsageSummary{};
            return false;
        }
    }

    return true;
}


bool SessionRepository::load_sessions_for_range(
    const QDateTime& range_start,
    const QDateTime& range_end,
    QList<SessionEntry>& result)
{
    m_last_error.clear();
    result.clear();

    if (!range_start.isValid()
        || !range_end.isValid()
        || range_start >= range_end) {
        m_last_error = "Invalid session query range.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    const QString start_text =
        range_start.toUTC().toString(Qt::ISODateWithMs);

    const QString end_text =
        range_end.toUTC().toString(Qt::ISODateWithMs);

    QSqlQuery query(db);

    if (!query.prepare(R"SQL(
        SELECT
            s.id,
            t.id,
            t.title,
            a.name,
            s.started_at_utc,
            s.ended_at_utc,
            s.planned_duration_ms,
            s.focused_duration_ms,
            s.effective_priority_snapshot
        FROM sessions AS s
        JOIN tasks AS t
            ON t.id = s.task_id
        JOIN task_archetypes AS a
            ON a.id = t.archetype_id
        WHERE s.started_at_utc < :range_end
          AND s.ended_at_utc > :range_start
        ORDER BY s.started_at_utc, s.id
    )SQL")) {
        m_last_error = query.lastError().text();
        return false;
    }

    query.bindValue(":range_start", start_text);
    query.bindValue(":range_end", end_text);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return false;
    }

    while (query.next()) {
        SessionEntry entry;

        entry.id = query.value(0).toLongLong();
        entry.task_id = query.value(1).toLongLong();
        entry.title = query.value(2).toString();
        entry.archetype_name = query.value(3).toString();

        entry.started_at = QDateTime::fromString(
            query.value(4).toString(), Qt::ISODateWithMs);

        entry.ended_at = QDateTime::fromString(
            query.value(5).toString(), Qt::ISODateWithMs);

        entry.planned_duration_ms =
            query.value(6).toLongLong();

        entry.focused_duration_ms =
            query.value(7).toLongLong();

        entry.priority_snapshot =
            query.value(8).toInt();

        if (!entry.started_at.isValid()
            || !entry.ended_at.isValid()) {
            m_last_error = "A stored session has an invalid timestamp.";
            result.clear();
            return false;
        }

        result.append(entry);
    }

    if (query.lastError().isValid()) {
        m_last_error = query.lastError().text();
        result.clear();
        return false;
    }

    return true;
}



    bool SessionRepository::rename_archetype(
    qint64 archetype_id,
    const QString& new_name)
{
    m_last_error.clear();

    const QString clean_name = new_name.trimmed();

    if (archetype_id <= 0 || clean_name.isEmpty()) {
        m_last_error = "A valid category and non-empty name are required.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.prepare(
            "UPDATE task_archetypes "
            "SET name = :name "
            "WHERE id = :id")) {
        m_last_error = query.lastError().text();
        return false;
            }

    query.bindValue(":name", clean_name);
    query.bindValue(":id", archetype_id);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return false;
    }

    if (query.numRowsAffected() != 1) {
        m_last_error = "Category not found or name unchanged.";
        return false;
    }

    return true;
}

    bool SessionRepository::update_archetype_priority(
        qint64 archetype_id,
        Priority default_priority)
{
    m_last_error.clear();

    const int priority =
        static_cast<int>(default_priority);

    if (archetype_id <= 0 || priority < 0 || priority > 4) {
        m_last_error = "Invalid category or priority.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.prepare(
            "UPDATE task_archetypes "
            "SET default_priority = :priority "
            "WHERE id = :id AND archived = 0")) {
        m_last_error = query.lastError().text();
        return false;
            }

    query.bindValue(":priority", priority);
    query.bindValue(":id", archetype_id);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return false;
    }

    if (query.numRowsAffected() != 1) {
        m_last_error = "Active category not found or priority unchanged.";
        return false;
    }

    return true;
}
    bool SessionRepository::archive_archetype(
        qint64 archetype_id)
{
    m_last_error.clear();

    if (archetype_id <= 0) {
        m_last_error = "Invalid category ID.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.prepare(
            "UPDATE task_archetypes "
            "SET archived = 1 "
            "WHERE id = :id AND archived = 0")) {
        m_last_error = query.lastError().text();
        return false;
            }

    query.bindValue(":id", archetype_id);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return false;
    }

    if (query.numRowsAffected() != 1) {
        m_last_error = "Active category not found.";
        return false;
    }

    return true;
}

    bool SessionRepository::delete_archetype(qint64 archetype_id)
{
    m_last_error.clear();

    if (archetype_id <= 0) {
        m_last_error = "A valid category ID is required.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    QSqlQuery query(db);

    if (!query.prepare(R"SQL(
        DELETE FROM task_archetypes
        WHERE id = :id
        AND NOT EXISTS (
            SELECT 1
            FROM tasks
            WHERE tasks.archetype_id = task_archetypes.id
        )
    )SQL")) {
        m_last_error = query.lastError().text();
        return false;
    }

    query.bindValue(":id", archetype_id);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return false;
    }

    if (query.numRowsAffected() != 1) {
        m_last_error =
            "Category does not exist or still has associated tasks.";
        return false;
    }

    return true;
}

    bool SessionRepository::load_all_archetypes(
        QList<TaskArchetype>& result)
{
    m_last_error.clear();
    result.clear();

    if (!database_is_ready()) {
        return false;
    }



    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    if (!db.isValid() || !db.isOpen()) {
        m_last_error = "Database connection is not available.";
        return false;
    }

    QSqlQuery query(db);

    if (!query.exec(
        "SELECT id, name, archived, default_priority "
        "FROM task_archetypes "
        "ORDER BY archived, name COLLATE NOCASE, id"))
    {
        m_last_error = query.lastError().text();
        return false;
    }

    while (query.next()) {
        result.append(TaskArchetype{
            query.value(0).toLongLong(),
            query.value(1).toString(),
            query.value(2).toInt() != 0,
            query.value(3).toInt()
        });
    }

    return true;
}

    bool SessionRepository::restore_archetype(
    qint64 archetype_id)
{
    m_last_error.clear();

    if (archetype_id <= 0) {
        m_last_error = "Invalid category ID.";
        return false;
    }

    if (!database_is_ready()) {
        return false;
    }

    const auto db =
        QSqlDatabase::database(m_connection_name, false);

    if (!db.isValid() || !db.isOpen()) {
        m_last_error = "Database connection is not available.";
        return false;
    }

    QSqlQuery query(db);

    query.prepare(
        "UPDATE task_archetypes "
        "SET archived = 0 "
        "WHERE id = :id AND archived = 1"
    );

    query.bindValue(":id", archetype_id);

    if (!query.exec()) {
        m_last_error = query.lastError().text();
        return false;
    }

    if (query.numRowsAffected() != 1) {
        m_last_error = "Archived category not found.";
        return false;
    }

    return true;
}

}