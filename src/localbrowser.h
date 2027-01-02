#pragma once

#include <QUrl>
#include <memory>

namespace ap {

class LocalBrowserHost final {
public:
    LocalBrowserHost();
    ~LocalBrowserHost();
    bool navigate(quintptr parent,const QUrl& url,QString& error);
    void resize();
private:
    struct Native;
    std::unique_ptr<Native> native_;
};

} // namespace ap
