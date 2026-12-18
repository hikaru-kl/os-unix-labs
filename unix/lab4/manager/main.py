import time
import pika

conn = pika.BlockingConnection(pika.ConnectionParameters("rabbit"))
ch = conn.channel()
ch.queue_declare(queue="tasks")

n = 0
while True:
    n += 1
    ch.basic_publish(exchange="", routing_key="tasks", body=str(n))
    print(f"manager: sent task {n}")
    time.sleep(1)
