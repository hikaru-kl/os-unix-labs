import json
import os
import random
import time

import pika
import redis

redis_client = redis.Redis(
    host=os.getenv("REDIS_HOST", "localhost"),
    port=6379,
    decode_responses=True,
)

MONSTERS = [
    "гоблин-разведчик",
    "костяной страж",
    "древний дракон",
    "призрачный рыцарь",
    "мимик в облике сундука",
]

REWARDS = [
    "мешок золотых монет",
    "зачарованный амулет",
    "древний свиток",
    "эликсир исцеления",
    "легендарный меч",
]


def connect_redis():
    while True:
        try:
            redis_client.ping()
            return
        except redis.RedisError as exc:
            print(f"Waiting for Redis: {exc}", flush=True)
            time.sleep(2)


def process_quest(channel, method, properties, body):
    try:
        quest = json.loads(body)
        quest_id = quest["id"]

        key = f"quest:{quest_id}"
        saved = redis_client.get(key)

        if saved is None:
            channel.basic_ack(delivery_tag=method.delivery_tag)
            return

        current = json.loads(saved)

        if current.get("status") == "completed":
            channel.basic_ack(delivery_tag=method.delivery_tag)
            return

        current["status"] = "processing"
        redis_client.set(key, json.dumps(current))

        difficulty = quest["difficulty"]
        time.sleep(random.uniform(2, 5))

        monster = random.choice(MONSTERS)
        reward = random.choice(REWARDS)

        gold = {
            "easy": random.randint(10, 50),
            "normal": random.randint(50, 150),
            "hard": random.randint(150, 400),
        }[difficulty]

        result = {
            **quest,
            "status": "completed",
            "monster": monster,
            "reward": reward,
            "gold": gold,
            "report": (
                f"Отряд исследовал локацию «{quest['title']}», "
                f"встретил противника: {monster}. "
                f"Награда: {reward} и {gold} золотых."
            ),
        }

        redis_client.set(key, json.dumps(result))

        print(
            f"Quest {quest_id} completed by "
            f"{os.getenv('HOSTNAME', 'worker')}",
            flush=True,
        )

        channel.basic_ack(delivery_tag=method.delivery_tag)

    except Exception as exc:
        print(f"Quest processing failed: {exc}", flush=True)

        channel.basic_nack(
            delivery_tag=method.delivery_tag,
            requeue=True,
        )


def main():
    connect_redis()

    while True:
        connection = None

        try:
            connection = pika.BlockingConnection(
                pika.ConnectionParameters(
                    host=os.getenv("RABBITMQ_HOST", "localhost"),
                    heartbeat=30,
                    blocked_connection_timeout=60,
                )
            )

            channel = connection.channel()
            channel.queue_declare(queue="quests", durable=True)
            channel.basic_qos(prefetch_count=1)
            channel.basic_consume(
                queue="quests",
                on_message_callback=process_quest,
            )

            print(
                f"Worker {os.getenv('HOSTNAME', 'worker')} ready",
                flush=True,
            )
            channel.start_consuming()

        except pika.exceptions.AMQPError as exc:
            print(f"RabbitMQ connection lost: {exc}", flush=True)
            time.sleep(3)

        finally:
            if connection is not None and connection.is_open:
                connection.close()


if __name__ == "__main__":
    main()
