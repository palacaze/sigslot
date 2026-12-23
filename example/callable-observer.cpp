#include <sigslot/signal.hpp>
#include <string>
#include <iostream>

struct button : sigslot::observer {
    sigslot::signal<> clicked;
    
    void click()
    {
        clicked();
    }
};

struct label : sigslot::observer {
    sigslot::signal<const std::string&> text_changed;
    
    void set_text(const std::string &new_text)
    {
        text_changed(new_text);
    }
};

int main() {
    button b;
    
    b.clicked.connect([](){ std::cout << "button clicked" << std::endl; });
    
    {
        label l;
        l.text_changed.connect(
            [](const std::string &t){ std::cout << "label text changed: " << t << std::endl; }
        );
        
        b.clicked.connect([&l](){ l.set_text("new_text"); }, &l);
        
        b.click();
    }

    b.click();

    return 0;
}

