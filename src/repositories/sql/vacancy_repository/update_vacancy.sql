-- Update rows in 'internview_schema.vacancies' where condition is met
UPDATE
    internview_schema.vacancies
SET
    title = $3,
    description = $4,
    requirements = $5,
    salary_range = $6,
    location = $7,
    work_mode = $8,
    experience_level = $9,
    updated_at = clock_timestamp()
WHERE
    id = $1 AND recruiter_id = $2
RETURNING
    id,
    recruiter_id,
    title,
    description,
    requirements,
    salary_range,
    location,
    work_mode,
    experience_level,
    is_active,
    created_at,
    updated_at;

