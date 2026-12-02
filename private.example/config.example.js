// Your own calendar server (docs/calendar-server.md). In private/, rename this file to
// config.js and set your URL and token. Both are needed: the token goes as an "Authorization: Bearer" header.
// Without this file the Next meeting row reads the phone's calendar.
module.exports = {
  CAL_URL: 'https://example.com/api/calendar/next',
  CAL_TOKEN: 'YOUR_CAL_TOKEN'
};
