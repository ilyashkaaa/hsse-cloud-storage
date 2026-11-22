#!/usr/bin/env bash
set -e

BASE_URL="${STORAGE_URL:-http://localhost:8082}"
FILE_ID="real_img_$(date +%s)"
FILE_NAME="real_image.png"
SAMPLE_IMG="storage-service/tests/fixtures/real_image.png"

GREEN='\033[0;32m'
RED='\033[0;31m'
BLUE='\033[0;34m'
YELLOW='\033[0;33m'
NC='\033[0m'

echo -e "${BLUE}=== Тестирование StorageService с реальной картинкой ===${NC}"
echo "URL сервиса: $BASE_URL"
echo "ID файла: $FILE_ID"
echo "Исходный файл: $SAMPLE_IMG"

if [ ! -f "$SAMPLE_IMG" ]; then
  SAMPLE_IMG="../$SAMPLE_IMG"
fi

if [ ! -f "$SAMPLE_IMG" ]; then
  echo -e "${RED}[ERROR] Исходный файл картинки не найден: $SAMPLE_IMG${NC}"
  exit 1
fi

ORIGINAL_SIZE=$(wc -c < "$SAMPLE_IMG" | tr -d ' ')
echo -e "Размер исходного изображения: ${YELLOW}${ORIGINAL_SIZE} байт${NC}"
echo ""

echo -n "1. Проверка /ping... "
PING_RESP=$(curl -s "$BASE_URL/ping" || true)
if echo "$PING_RESP" | grep -q "pong"; then
  echo -e "${GREEN}[OK]${NC} $PING_RESP"
else
  echo -e "${RED}[FAIL] Сервис недоступен на $BASE_URL${NC}"
  echo "Запустите сервис: ./cmake-build-debug/storage-service/storage_service или docker compose up -d"
  exit 1
fi

IMAGE_BASE64=$(base64 < "$SAMPLE_IMG" | tr -d '\r\n')

echo -n "2. Загрузка реальной картинки в S3 (POST /api/v1/file)... "
PAYLOAD=$(cat <<EOF
{
  "fileId": "$FILE_ID",
  "fileName": "$FILE_NAME",
  "contentType": "image/png",
  "userId": "usr_real_test",
  "content": "$IMAGE_BASE64"
}
EOF
)

UPLOAD_RESP=$(curl -s -X POST "$BASE_URL/api/v1/file" \
  -H "Content-Type: application/json" \
  -d "$PAYLOAD")

if echo "$UPLOAD_RESP" | grep -q '"ok":true'; then
  echo -e "${GREEN}[OK] 200 OK${NC}"
  echo "   Ответ сервера: $UPLOAD_RESP"
else
  echo -e "${RED}[FAIL] Ошибка загрузки:${NC} $UPLOAD_RESP"
  exit 1
fi

echo -n "3. Скачивание картинки обратно (GET /api/v1/file/$FILE_ID)... "
DOWNLOAD_FILE="/tmp/downloaded_${FILE_NAME}"
rm -f "$DOWNLOAD_FILE"
HTTP_STATUS=$(curl -s -w "%{http_code}" -o "$DOWNLOAD_FILE" "$BASE_URL/api/v1/file/$FILE_ID")

if [ "$HTTP_STATUS" -eq 200 ] && [ -s "$DOWNLOAD_FILE" ]; then
  DL_SIZE=$(wc -c < "$DOWNLOAD_FILE" | tr -d ' ')
  echo -e "${GREEN}[OK] 200 OK ($DL_SIZE байт)${NC}"
else
  echo -e "${RED}[FAIL] Ошибка скачивания (HTTP $HTTP_STATUS)${NC}"
  exit 1
fi

echo -n "4. Проверка бинарной идентичности (cmp)... "
if cmp -s "$SAMPLE_IMG" "$DOWNLOAD_FILE"; then
  echo -e "${GREEN}[OK] Скачанный файл на 100% байт-в-байт идентичен оригиналу!${NC}"
else
  echo -e "${RED}[FAIL] Файлы различаются!${NC}"
  exit 1
fi

echo -n "5. Проверка типа файла (file utility)... "
FILE_INFO=$(file "$DOWNLOAD_FILE")
echo -e "${GREEN}[OK]${NC} $FILE_INFO"

echo -n "6. Удаление картинки из S3 (DELETE /api/v1/file/$FILE_ID)... "
DEL_RESP=$(curl -s -X DELETE "$BASE_URL/api/v1/file/$FILE_ID")
if echo "$DEL_RESP" | grep -q '"status":"deleted"'; then
  echo -e "${GREEN}[OK] Файл успешно удален${NC}"
else
  echo -e "${RED}[FAIL] Ошибка удаления:${NC} $DEL_RESP"
  exit 1
fi

echo -n "7. Проверка повторного запроса (GET /api/v1/file/$FILE_ID -> 404)... "
HTTP_STATUS=$(curl -s -w "%{http_code}" -o /dev/null "$BASE_URL/api/v1/file/$FILE_ID")
if [ "$HTTP_STATUS" -eq 404 ]; then
  echo -e "${GREEN}[OK] 404 Not Found (файла больше нет в хранилище)${NC}"
else
  echo -e "${RED}[FAIL] Получен код $HTTP_STATUS вместо 404${NC}"
  exit 1
fi

echo ""
echo -e "${GREEN}======================================================${NC}"
echo -e "${GREEN}  ✓ Тест с реальной картинкой успешно пройден!        ${NC}"
echo -e "${GREEN}======================================================${NC}"
rm -f "$DOWNLOAD_FILE"
