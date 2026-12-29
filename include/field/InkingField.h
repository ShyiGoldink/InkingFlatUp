#pragma once

#include <widget/InkingWidget.h>

class InkingField : public InkingWidget {
public:
    InkingField(InkingWidget* parent, const InkingAnchorData& data)
        : InkingWidget(parent, data, Tag::Field) {}
};
