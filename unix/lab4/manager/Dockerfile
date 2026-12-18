FROM python:3.12-alpine
WORKDIR /app
RUN pip install --no-cache-dir pika
COPY main.py .
CMD [ "python", "-u", "main.py" ]
