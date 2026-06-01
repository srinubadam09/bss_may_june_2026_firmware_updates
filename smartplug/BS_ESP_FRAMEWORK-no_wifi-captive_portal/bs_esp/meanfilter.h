#include <vector>

class MeanPowerFilter {
   public:
    MeanPowerFilter() {
        _data.clear();
        _index = 0;
    }

    ~MeanPowerFilter() {
        _data.clear();
    }

    virtual void reset() {
        _data.clear();
        _index = 0;
    }

    virtual void add(double value) {
        _data.push_back(value);
        _index++;
    }

    virtual double mean(bool do_reset = false) {
        double avg = 0;

        if (_data.size() > 0) {
            double sum = 0;
            for (unsigned char i = 0; i < _data.size(); i++) {
                sum += _data[i];
            }
            avg = sum / _data.size();
        }

        if (do_reset) reset();

        return avg;
    }

    virtual unsigned int count() {
        return _data.size();
    }

   private:
    std::vector<double> _data;
    unsigned char _index;
};