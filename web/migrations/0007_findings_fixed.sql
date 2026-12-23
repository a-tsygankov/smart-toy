-- Problems fixed in the toy's rules, marked in the report from this deploy on.
UPDATE findings SET status = 'fixed', fixed_in = 'https://github.com/a-tsygankov/smart-toy/pull/86',
  changed_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), changed_by = 'PR 86'
WHERE status = 'open' AND id IN ('matches', 'window', 'good-night', 'small-yes', 'hesitation', 'why-snow', 'translate',
  'riddle-turn', 'bored', 'address', 'sad');
