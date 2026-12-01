SELECT
    v.recruiter_id
FROM
    internview_schema.applications AS a
    JOIN internview_schema.vacancies AS v ON v.id = a.vacancy_id
WHERE
    a.id = $1;

