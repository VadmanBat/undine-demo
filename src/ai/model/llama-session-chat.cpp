// Created by Vadim on 19.10.2026.

#include "ai/model/llama-session.hpp"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>

void LlamaSession::cancel() {
    if (reply_ == nullptr) {
        return;
    }
    QNetworkReply* reply = reply_;
    reply_               = nullptr;
    reply->abort();
    reply->deleteLater();
}

void LlamaSession::take_turn(int token) {
    auto* reply = qobject_cast<QNetworkReply*>(sender());
    if (reply == nullptr) {
        return;
    }
    if (reply == reply_) {
        reply_ = nullptr;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray body;
    if (reply->isReadable()) {
        body = reply->readAll();
    }
    const auto error = reply->error();
    reply->deleteLater();
    if (token != token_ || stopping_) {
        return;
    }
    if (error != QNetworkReply::NoError || status >= 400) {
        const QString detail = QString::fromUtf8(body).trimmed();
        if (detail.contains(QStringLiteral("parse_error")) || detail.contains(QStringLiteral("parse error"))) {
            QJsonObject message;
            message.insert(QStringLiteral("role"), QStringLiteral("assistant"));
            message.insert(QStringLiteral("content"), QString());
            emit turnReady(message);
            return;
        }
        emit failed(detail.isEmpty() ? QStringLiteral("Модель не ответила.") : detail.left(500));
        return;
    }
    const QJsonObject root   = QJsonDocument::fromJson(body).object();
    const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty()) {
        emit failed(QStringLiteral("Пустой ответ модели."));
        return;
    }
    emit turnReady(choices.at(0).toObject().value(QStringLiteral("message")).toObject());
}

void LlamaSession::complete(const QJsonArray& messages, const QJsonArray& tools) {
    if (!ready_ || stopping_) {
        return;
    }
    ++token_;
    const int token = token_;
    cancel();
    QJsonObject body;
    body.insert(QStringLiteral("messages"), messages);
    if (!tools.isEmpty()) {
        body.insert(QStringLiteral("tools"), tools);
        body.insert(QStringLiteral("tool_choice"), QStringLiteral("auto"));
    }
    body.insert(QStringLiteral("stream"), false);
    body.insert(QStringLiteral("temperature"), 0.1);
    body.insert(QStringLiteral("max_tokens"), 1600);
    QNetworkRequest request{QUrl(base_url_ + QStringLiteral("/v1/chat/completions"))};
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(120000);
    reply_ = network_->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply_, &QNetworkReply::finished, this, [this, token] { take_turn(token); });
}
