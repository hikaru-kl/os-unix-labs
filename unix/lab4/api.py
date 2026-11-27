import json
import os
import time
import uuid

import pika
import redis
from flask import Flask, jsonify, render_template, request

app = Flask(__name__)

redis_client = redis.Redis(
    host=os.getenv("REDIS_HOST", "localhost"),
    port=6379,
    decode_responses=True,
)


def connect_redis():
    while True:
        try:
            redis_client.ping()
            print("Connected to Redis", flush=True)
            return
        except redis.RedisError as exc:
            print(f"Waiting for Redis: {exc}", flush=True)
            time.sleep(2)


def publish_quest(quest):
    while True:
        connection = None
        try:
            connection = pika.BlockingConnection(
                pika.ConnectionParameters(
                    host=os.getenv("RABBITMQ_HOST", "localhost"),
                    connection_attempts=3,
                    retry_delay=2,
                )
            )
            channel = connection.channel()
            channel.queue_declare(
                queue="quests",
                durable=True,
            )
            channel.basic_publish(
                exchange="",
                routing_key="quests",
                body=json.dumps(quest),
                properties=pika.BasicProperties(
                    delivery_mode=2,
                    content_type="application/json",
                ),
            )
            return
        except pika.exceptions.AMQPError as exc:
            print(f"Waiting for RabbitMQ: {exc}", flush=True)
            time.sleep(2)
        finally:
            if connection is not None and connection.is_open:
                connection.close()


@app.get("/")
def index():
    return render_template("index.html")


@app.post("/api/quests")
def create_quest():
    data = request.get_json(silent=True) or request.form

    title = str(data.get("title", "")).strip()
    difficulty = str(data.get("difficulty", "normal")).lower()

    if not title or len(title) > 100:
        return jsonify(error="Название квеста должно содержать от 1 до 100 символов"), 400

    if difficulty not in {"easy", "normal", "hard"}:
        return jsonify(error="Неизвестная сложность"), 400

    quest_id = str(uuid.uuid4())
    quest = {
        "id": quest_id,
        "title": title,
        "difficulty": difficulty,
    }

    redis_client.set(
        f"quest:{quest_id}",
        json.dumps({
            **quest,
            "status": "queued",
        }),
    )

    try:
        publish_quest(quest)
    except Exception:
        redis_client.delete(f"quest:{quest_id}")
        app.logger.exception("Could not publish quest")
        return jsonify(error="Не удалось отправить квест в очередь"), 503

    return jsonify(id=quest_id, status="queued"), 202


@app.get("/api/quests/<quest_id>")
def get_quest(quest_id):
    result = redis_client.get(f"quest:{quest_id}")

    if result is None:
        return jsonify(error="Квест не найден"), 404

    return jsonify(json.loads(result))


if __name__ == "__main__":
    connect_redis()
    app.run(host="0.0.0.0", port=5000)
