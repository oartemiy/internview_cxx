-- Select all rows from 'internview_schema.applications'
SELECT
    a.*
FROM
    internview_schema.applications AS a
    JOIN internview_schema.vacancies AS v ON v.id = a.vacancy_id
WHERE
    v.recruiter_id = $1;

