// Мок NotificationService для локальной разработки.
// Отвечает как настоящий C++ сервис (контракт из корневого README) и печатает тела запросов в лог.
const http = require('http');

const PORT = process.env.SERVER_PORT || 8081;

function sendJson(res, status, body) {
  res.writeHead(status, { 'Content-Type': 'application/json' });
  res.end(JSON.stringify(body));
}

function handleNotification(req, res) {
  let raw = '';
  req.on('data', (chunk) => (raw += chunk));
  req.on('end', () => {
    console.log(`[mock] ${req.method} ${req.url} content-type=${req.headers['content-type']} body=${raw}`);
    let event;
    try {
      event = JSON.parse(raw);
    } catch (e) {
      return sendJson(res, 400, { status: 'error', ok: false, message: 'Ожидался JSON в теле запроса' });
    }
    // Те же обязательные поля, что проверяет настоящий сервис.
    if (typeof event.eventId !== 'string' || typeof event.eventType !== 'string'
        || typeof event.user !== 'object' || event.user === null) {
      return sendJson(res, 400, { status: 'error', ok: false, message: 'Нет eventId, eventType или user' });
    }
    sendJson(res, 200, { eventId: event.eventId, ok: true, status: 'success' });
  });
}

http.createServer((req, res) => {
  if (req.method === 'GET' && req.url === '/ping') {
    return sendJson(res, 200, { service: 'NotificationService (mock)', status: 'pong' });
  }
  if (req.method === 'POST' && (req.url === '/api/v1/notification' || req.url === '/notify')) {
    return handleNotification(req, res);
  }
  sendJson(res, 404, { status: 'error', ok: false, message: 'not found' });
}).listen(PORT, () => console.log(`[mock] NotificationService mock слушает порт ${PORT}`));
